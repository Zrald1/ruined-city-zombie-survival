// Ruined City -- horde spawner implementation.
#include "RCZombieSpawner.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Sound/SoundWave.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "RCHordeMarker.h"
#include "RCZombieCharacter.h"
#include "RC.h"
#include "RCZombieAIController.h" // Sibling-owned (zombie-core); integrated by parent.
#include "RCGameMode.h"
#include "RCPlayerCharacter.h"
#include "RCSafeZone.h"
#include "Components/BoxComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace
{
	/** Street level band around the city plane (z = 0). The ground plane sits
	 *  at z = -2 cm and the road slabs are 10 cm thick centred at z = 5 cm, so
	 *  every legitimate street-level spawn is well inside this band while a
	 *  rooftop of even the lowest filler building (>= 3 m) is far outside. */
	constexpr float RCGroundLevelBandCm = 150.0f;

	/** Building-mesh content folder token (same one RCRooftopThrower uses to
	 *  recognise building geometry: landmarks, Tripo shells and user GLBs). */
	const TCHAR* const RCBuildingMeshPathToken = TEXT("/Game/RuinedCity/Buildings/");
	/** ...except the enterable structures: their per-poly interiors have a
	 *  real walkable ground floor, and the generator re-homes the interior
	 *  hordes (HORDE_COMMERCIAL / HORDE_SUBWAY) into those buildings. */
	const TCHAR* const RCEnterableMeshPathToken = TEXT("/Game/RuinedCity/Buildings/Enterable/");

	/** Editor labels are only meaningful in editor builds (RCDayNightCycle
	 *  reads them the same way). */
	FString RCActorLabel(const AActor* Actor)
	{
#if WITH_EDITOR
		return Actor ? Actor->GetActorLabel() : FString();
#else
		return FString();
#endif
	}

	/** True when the actor's NAME or editor LABEL carries Prefix (runtime
	 *  world names come from the editor placement, so RC_Building_* survives
	 *  into the packaged name as well). */
	bool RCActorNameHasPrefix(const AActor* Actor, const TCHAR* Prefix)
	{
		if (!Actor)
		{
			return false;
		}
		if (Actor->GetName().StartsWith(Prefix, ESearchCase::IgnoreCase))
		{
			return true;
		}
		const FString Label = RCActorLabel(Actor);
		return !Label.IsEmpty() && Label.StartsWith(Prefix, ESearchCase::IgnoreCase);
	}

	/** True when the hit component's static mesh lives under the Buildings
	 *  content folder AND is not one of the enterable (ground-floor walkable)
	 *  structures. This catches building actors whose runtime name is a
	 *  generic StaticMeshActor label. */
	bool RCHitIsBuildingMesh(const UPrimitiveComponent* Component)
	{
		const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(Component);
		if (!SM)
		{
			return false;
		}
		const UStaticMesh* Mesh = SM->GetStaticMesh();
		if (!Mesh)
		{
			return false;
		}
		const FString MeshPath = Mesh->GetPathName();
		if (!MeshPath.Contains(RCBuildingMeshPathToken))
		{
			return false;
		}
		return !MeshPath.Contains(RCEnterableMeshPathToken);
	}

	/** True when the hit actor is building/landmark geometry (roof, wall top,
	 *  scaffolding) rather than street, road slab, cover or ground plane. */
	bool RCHitIsBuildingActor(const AActor* Actor, const UPrimitiveComponent* Component)
	{
		if (!Actor)
		{
			return false;
		}
		// RC_Enterable_* is deliberately NOT rejected by name: those are the
		// enterable structures whose per-poly interior has a real walkable
		// GROUND floor at z = 0, and the generator re-homes the interior
		// hordes (HORDE_COMMERCIAL / HORDE_SUBWAY) inside them. Their roofs
		// are >= 6 m up, so the +/-150 cm street band above already rejects
		// them (and RCHitIsBuildingMesh excludes the Enterable content folder).
		if (RCActorNameHasPrefix(Actor, TEXT("RC_Building_"))
			|| RCActorNameHasPrefix(Actor, TEXT("RC_Landmark_")))
		{
			return true;
		}
		return RCHitIsBuildingMesh(Component);
	}

	/** Per-path rate limiter for roof-reject telemetry (one line per second per
	 *  path; the suppressed tally is reported on the next emitted line). */
	struct RCRoofRejectLogState
	{
		double LastLogTime = -1000.0;
		int32 Suppressed = 0;
	};

	/** Function-local static (no file-scope TMap ctor/dtor at shutdown). */
	TMap<FName, RCRoofRejectLogState>& RoofRejectLog()
	{
		static TMap<FName, RCRoofRejectLogState> State;
		return State;
	}
}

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
	// Endless horde state.
	PendingHordeSpawns = 0;
	HordeSpawnCounter = 0;
	HordeWaveIndex = 0;
	HordeNextWaveTime = 0.0f;
	HordeLogTimer = 0.0f;
	HordeWaveRejectsNav = 0;
	HordeWaveRejectsOverlap = 0;
	HordeWaveRejectsGround = 0;
	HordeWaveRejectsOther = 0;
	HordeWaveRejectsRoof = 0;
	HordeWaveMinDistM = 0.0f;
	bHordeRejectLogPending = false;
	bHordeVictory = false;
	bHordeLoggedVictory = false;
	bHordeAlarmRaised = false;
	HordeAlertWave = nullptr;
	WolfHowlWave = nullptr;
}

void URCZombieSpawner::RaiseHordeAlarm(EZombieKind SpotterKind, const FVector& Location)
{
	if (bHordeAlarmRaised)
	{
		return; // Latched: exactly one alarm cue per run.
	}
	bHordeAlarmRaised = true;

	const bool bWolfSpotter = (SpotterKind == EZombieKind::Wolf);
	const TCHAR* AssetName = bWolfSpotter ? TEXT("sfx_wolf_howl") : TEXT("sfx_horde_alert");
	// Pick the cached wave slot (no lvalue-reference tricks on TObjectPtr).
	TObjectPtr<USoundWave>& Cached = bWolfSpotter ? WolfHowlWave : HordeAlertWave;
	if (!Cached)
	{
		// Same asset-path convention as URCGameAudio::LoadWave:
		// /Game/RuinedCity/Audio/<Name>.<Name> (imported by import_ruined_audio.py).
		const FString Path = FString(TEXT("/Game/RuinedCity/Audio/")) + AssetName
			+ TEXT(".") + AssetName;
		Cached = LoadObject<USoundWave>(nullptr, *Path);
	}
	USoundWave* Wave = Cached.Get();
	if (Wave)
	{
		// 2D on purpose: the alarm is a global horde event and must be fully
		// audible wherever the player is when the spotter sees them.
		UGameplayStatics::PlaySound2D(this, Wave, FMath::Max(0.0f, HordeAlarmVolume), 1.0f);
	}
	else
	{
		UE_LOG(LogRC, Warning, TEXT("Horde: alarm cue asset %s missing; alarm raised silently."), AssetName);
	}
	UE_LOG(LogRC, Log, TEXT("Horde: ALARM raised by %s spotter at %s -> %s (all %d live horde zombies now rush)."),
		bWolfSpotter ? TEXT("wolf") : TEXT("humanoid"), *Location.ToString(), AssetName, CountAlive());

	// Nothing to push per zombie: every spawner-owned zombie already carries
	// bAlwaysChase (it means "horde member"), and both the brain (TickBrain)
	// and the character's chase-speed invariant gate the rush on IsHordeAlarmed().
	// Flipping the flag here therefore covers live, culled, pooled and
	// future-spawned zombies at once.
}

void URCZombieSpawner::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CullTimerHandle);
		World->GetTimerManager().ClearTimer(HordeTimerHandle);
	}
	else
	{
		CullTimerHandle.Invalidate();
		HordeTimerHandle.Invalidate();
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

	// Endless running horde: wave schedule on WORLD time (first wave one full
	// interval after start) + batched spawning + 5 s status log.
	HordeNextWaveTime = InWorld.GetTimeSeconds() + FMath::Max(1.0f, HordeWaveInterval);
	HordeLogTimer = 0.0f;
	InWorld.GetTimerManager().SetTimer(HordeTimerHandle, this,
		&URCZombieSpawner::HordeTick, FMath::Max(0.05f, HordeSpawnInterval), true);

	// -RCHordeShot: 45 s after start, turn the view onto the nearest zombie and
	// capture Saved/Screenshots/WindowsEditor/RCHorde.png for verification.
	if (FParse::Param(FCommandLine::Get(), TEXT("RCHordeShot")))
	{
		InWorld.GetTimerManager().SetTimer(HordeShotHandle, this,
			&URCZombieSpawner::HordeShotCapture, 25.0f, false);
		UE_LOG(LogRC, Log, TEXT("Horde: -RCHordeShot armed (25s)."));
	}

	UE_LOG(LogRC, Log, TEXT("URCZombieSpawner: spawned %d zombies in %d hordes (%d markers)."),
		TotalSpawned, HordeRows.Num(), Markers.Num());
	UE_LOG(LogRC, Log, TEXT("Horde: endless waves armed (interval=%.0fs size=%d cap=%d target=%d)."),
		HordeWaveInterval, HordeWaveSize, MaxAliveHorde, HordeKillTarget);
}

URCZombieSpawner* URCZombieSpawner::Get(const UWorld* World)
{
	if (const UWorld* MutableWorld = const_cast<UWorld*>(World))
	{
		return MutableWorld->GetSubsystem<URCZombieSpawner>();
	}
	return nullptr;
}

void URCZombieSpawner::LogSpawnProximity(const UWorld* World, const TCHAR* Path, EZombieKind Kind,
	const FVector& Location)
{
	if (!World)
	{
		return;
	}
	const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!Player)
	{
		return;
	}
	const float DistCm = FVector::Dist2D(Location, Player->GetActorLocation());
	if (DistCm >= 2500.0f)
	{
		return; // Common case: silent, zero log cost.
	}
	UE_LOG(LogRC, Log, TEXT("ZombieSpawn: path=%s kind=%d dist_m=%.1f"),
		Path, (int32)Kind, DistCm / 100.0f);
}

bool URCZombieSpawner::IsAtGroundLevel(const UWorld* World, const FVector& LocationUE,
	FString* OutWhy)
{
	if (OutWhy)
	{
		OutWhy->Reset();
	}
	if (!World)
	{
		if (OutWhy)
		{
			*OutWhy = TEXT("no_world");
		}
		return false;
	}
	// Street level is a FLAT z = 0 plane (ground slab at z = -2 cm, road slabs
	// 10 cm thick centred at z = 5 cm), so the candidate's own Z is already a
	// reliable reject: a validated spawn centre is floor Z + capsule half
	// height + 4 cm clearance (<= ~130 cm even for a Brute), while the lowest
	// filler rooftops are metres above it. The trace below is the authoritative
	// check; this band only refuses absurd input early and cheaply.
	if (FMath::Abs(LocationUE.Z) > RCGroundLevelBandCm)
	{
		if (OutWhy)
		{
			*OutWhy = FString::Printf(TEXT("z_band=%.0f"), LocationUE.Z);
		}
		return false;
	}
	// Downward trace from 50 cm above the candidate, 400 cm of reach: it has to
	// pass through a capsule centre (<= 130 cm) and still see the street plane.
	const FVector TraceStart = LocationUE + FVector(0.0f, 0.0f, 50.0f);
	const FVector TraceEnd = LocationUE - FVector(0.0f, 0.0f, 400.0f);
	FCollisionQueryParams Params(FName(TEXT("RCGroundLevelProbe")), false);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Params)
		|| !Hit.bBlockingHit)
	{
		if (OutWhy)
		{
			*OutWhy = TEXT("no_floor");
		}
		return false;
	}
	if (Hit.ImpactNormal.Z < 0.5f)
	{
		if (OutWhy)
		{
			*OutWhy = TEXT("not_a_floor");
		}
		return false;
	}
	// The traced surface must be the street plane itself: anything higher is a
	// roof, a canopy, a low wall top or a scaffold deck.
	if (FMath::Abs(Hit.ImpactPoint.Z) > RCGroundLevelBandCm)
	{
		if (OutWhy)
		{
			*OutWhy = FString::Printf(TEXT("floor_z=%.0f"), Hit.ImpactPoint.Z);
		}
		return false;
	}
	if (RCHitIsBuildingActor(Hit.GetActor(), Hit.GetComponent()))
	{
		if (OutWhy)
		{
			*OutWhy = FString::Printf(TEXT("building_actor=%s"),
				Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"));
		}
		return false;
	}
	return true;
}

void URCZombieSpawner::LogGroundReject(const UWorld* World, const TCHAR* Path,
	const FVector& LocationUE, const FString& Why)
{
	const UWorld* LogWorld = World;
	double Now = 0.0;
	if (LogWorld)
	{
		Now = LogWorld->GetTimeSeconds();
	}
	const FName Key(Path ? Path : TEXT("unknown"));
	RCRoofRejectLogState& State = RoofRejectLog().FindOrAdd(Key);
	if (Now - State.LastLogTime < 1.0)
	{
		++State.Suppressed; // Same flood guard role as the per-horde log-once keys.
		return;
	}
	State.LastLogTime = Now;
	const int32 Suppressed = State.Suppressed;
	State.Suppressed = 0;
	const APawn* Player = LogWorld ? UGameplayStatics::GetPlayerPawn(LogWorld, 0) : nullptr;
	const float DistCm = Player ? FVector::Dist2D(LocationUE, Player->GetActorLocation()) : -1.0f;
	UE_LOG(LogRC, Log,
		TEXT("ZombieSpawn: path=%s roof_reject=1 z=%.0f dist_m=%.1f why=%s suppressed=%d"),
		Path ? Path : TEXT("unknown"), LocationUE.Z, DistCm / 100.0f,
		Why.IsEmpty() ? TEXT("-") : *Why, Suppressed);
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
	// CSV/marker homes sit at marker altitude, and the shared validator expects
	// a CANDIDATE AT FLOOR ALTITUDE (it traces the ground itself and lifts the
	// capsule by its own half-height + clearance). Snap the raw home band down
	// onto its floor first so the old "capsule centre on the marker" input can
	// never feed the validator a point that overlaps the ground slab.
	FVector HomeBand = HomeUE;
	if (UWorld* W = World)
	{
		const FVector TraceStart = HomeUE + FVector(0.0f, 0.0f, 200.0f);
		const FVector TraceEnd = HomeUE - FVector(0.0f, 0.0f, 900.0f);
		FHitResult FloorHit;
		FCollisionQueryParams FloorParams(FName(TEXT("RCHordeHomeFloor")), false);
		if (W->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd,
			ECC_WorldStatic, FloorParams))
		{
			HomeBand = FloorHit.ImpactPoint;
		}
	}
	if (!FindClearSpawnLocation(World, Row, HomeBand, Kind, SpawnLoc))
	{
		// No validated point anywhere near the horde: skip rather than spawn
		// a zombie inside wall geometry. The helper already logged the skip.
		return nullptr;
	}
	const float Yaw = SpawnRng.FRand() * 360.0f;

	ARCZombieCharacter* NewZombie = AcquireFromPool(SpawnLoc, Yaw);
	const bool bReusedFromPool = (NewZombie != nullptr); // already logged as path=pool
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
	// Endless horde: every zombie (CSV/marker horde and waves) permanently
	// chases the player at chase speed from spawn.
	NewZombie->bAlwaysChase = true;
	// Cheap corpses: every zombie is cleaned up ~5 s after death.
	NewZombie->bPersistCorpse = false;
	NewZombie->CorpseLifeSpan = FMath::Max(0.5f, HordeCorpseLifeSpan);
	NewZombie->Tags.AddUnique(Row.HordeId);
	NewZombie->OnDestroyed.AddUniqueDynamic(this, &URCZombieSpawner::HandleZombieDestroyed);

	FRCTrackedZombie Entry;
	Entry.Zombie = NewZombie;
	Entry.HordeId = Row.HordeId;
	Tracked.Add(Entry);
	++TotalSpawned;
	if (!bReusedFromPool)
	{
		LogSpawnProximity(World, TEXT("marker"), Kind, NewZombie->GetActorLocation());
	}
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
		// A pooled re-acquire is a TELEPORT, so the nudged point gets the same
		// hard player floor as a fresh spawn. Too close: drop this entry and
		// let the caller spawn fresh at its already-floored scatter point -
		// never teleport a hidden body into the player's lap.
		if (!IsClearOfPlayer(SafeLoc))
		{
			continue;
		}
		// Re-teleport is a spawn: the nudged point gets the same street-level
		// gate as a fresh spawn. A pooled body may never be teleported onto a
		// roof (the navmesh nudge inside the validator can do exactly that);
		// drop this entry and let the caller spawn fresh at its already-gated
		// scatter point.
		{
			FString RoofWhy;
			if (!IsAtGroundLevel(GetWorld(), SafeLoc, &RoofWhy))
			{
				LogGroundReject(GetWorld(), TEXT("pool"), SafeLoc, RoofWhy);
				continue;
			}
		}
		Pooled->SetActorLocation(SafeLoc, false, nullptr, ETeleportType::TeleportPhysics);
		Pooled->SetActorRotation(FRotator(0.0f, YawDeg, 0.0f));
		Pooled->SetActorHiddenInGame(false);
		Pooled->SetActorEnableCollision(true);
		Pooled->SetActorTickEnabled(true);
		if (AController* C = Pooled->GetController())
		{
			C->SetActorTickEnabled(true);
		}
		LogSpawnProximity(GetWorld(), TEXT("pool"), Pooled->ZombieKind, Pooled->GetActorLocation());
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
		if (ARCZombieCharacter::ValidateSpawnLocation(World, Grounded, Kind, Validated, FString())
			&& IsClearOfPlayer(Validated))
		{
			// STREET-LEVEL GATE on the FINAL validated point (after the
			// validator's navmesh nudge): a scatter candidate that snapped up
			// onto a low rooftop inside the 8 m navmesh volume would strand
			// the zombie, so it is rejected and the next candidate is tried.
			FString RoofWhy;
			if (!IsAtGroundLevel(World, Validated, &RoofWhy))
			{
				LogGroundReject(World, TEXT("scatter"), Validated, RoofWhy);
				continue;
			}
			OutLocation = Validated;
			return true;
		}
	}
	const FVector HomeGrounded = SnapToGround(World, HomeUE, false);
	FVector Validated;
	const FString Key = FString::Printf(TEXT("horde:%s"), *Row.HordeId.ToString());
	// Home is the last resort, but the hard player floor still applies: a marker
	// home that sits on top of the player must skip the spawn, not drop a body
	// into melee range.
	if (ARCZombieCharacter::ValidateSpawnLocation(World, HomeGrounded, Kind, Validated, Key)
		&& IsClearOfPlayer(Validated))
	{
		// Same rooftop gate on the home last resort: a horde home that sits
		// on (or nav-snaps onto) a building roof must skip the spawn, not
		// strand a body up there.
		FString RoofWhy;
		if (!IsAtGroundLevel(World, Validated, &RoofWhy))
		{
			LogGroundReject(World, TEXT("home"), Validated, RoofWhy);
			return false;
		}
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
		if (Entry.Zombie.Get() == DeadZombie)
		{
			if (!Entry.bDead)
			{
				Entry.bDead = true;
				++TotalKilled; // Tracked zombie: counted exactly once.
			}
			return;
		}
	}
	// Untracked zombie (e.g. ARCSpawnDirector defense wave): the win counter
	// counts EVERY zombie death, so credit it here. Its OnDestroyed is not
	// bound to this spawner, so this cannot double count.
	if (const ARCZombieCharacter* Zombie = Cast<ARCZombieCharacter>(DeadZombie))
	{
		if (Zombie->IsDead())
		{
			++TotalKilled;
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
	// Endless horde win rule: 10,000 kills (any zombie) -> victory, spawning stops.
	if (!bHordeVictory && HordeKillTarget > 0 && TotalKilled >= HordeKillTarget)
	{
		bHordeVictory = true;
		PendingHordeSpawns = 0;
		if (!bHordeLoggedVictory)
		{
			bHordeLoggedVictory = true;
			UE_LOG(LogRC, Log, TEXT("Horde: VICTORY kills=%d alive=%d spawned=%d"),
				TotalKilled, Alive, TotalSpawned);
			if (UWorld* World = GetWorld())
			{
				if (ARCGameMode* GM = Cast<ARCGameMode>(World->GetAuthGameMode()))
				{
					GM->ShowHUDToast(FText::FromString(TEXT("VICTORY - 10,000 zombies killed")));
				}
			}
		}
	}
	if (bForce || Alive != LastBroadcastAlive
		|| TotalSpawned != LastBroadcastSpawned || TotalKilled != LastBroadcastKilled)
	{
		LastBroadcastAlive = Alive;
		LastBroadcastSpawned = TotalSpawned;
		LastBroadcastKilled = TotalKilled;
		OnZombieCountsChanged.Broadcast(Alive, TotalSpawned, TotalKilled);
	}
}

// ---- Endless running horde -------------------------------------------------

void URCZombieSpawner::ReconcileTracked()
{
	// One pass keeps the tracking array small (corpses drop out once dead) and
	// counts every unreported death exactly once.
	for (int32 i = Tracked.Num() - 1; i >= 0; --i)
	{
		ARCZombieCharacter* Z = Tracked[i].Zombie.Get();
		if (!Z || Z->IsDead())
		{
			if (!Tracked[i].bDead)
			{
				++TotalKilled;
			}
			Tracked.RemoveAt(i);
		}
	}
}

bool URCZombieSpawner::IsNearSafeZone(UWorld* World, const FVector& Point) const
{
	if (!World)
	{
		return false;
	}
	for (TActorIterator<ARCSafeZone> It(World); It; ++It)
	{
		const ARCSafeZone* Zone = *It;
		if (!Zone || !Zone->Zone)
		{
			continue;
		}
		const FVector Rel = Zone->Zone->GetComponentTransform().InverseTransformPosition(Point);
		const FVector E = Zone->Zone->GetUnscaledBoxExtent() + FVector(HordeSafeZoneMarginCm);
		if (FMath::Abs(Rel.X) <= E.X && FMath::Abs(Rel.Y) <= E.Y)
		{
			return true; // Never spawn inside / right next to the start safe zone.
		}
	}
	return false;
}

EZombieKind URCZombieSpawner::HordeKindForIndex(int32 Index) const
{
	const float WolfPct = FMath::Clamp(HordeWolfFraction, 0.0f, 1.0f);
	const int32 WolfEvery = WolfPct <= 0.0f ? 0 : FMath::Max(2, FMath::RoundToInt(1.0f / WolfPct));
	if (WolfEvery > 0 && (Index % WolfEvery) == 0)
	{
		return EZombieKind::Wolf;
	}
	switch (((Index / 3) % 3 + 3) % 3)
	{
	case 0: return EZombieKind::Runner;
	case 1: return EZombieKind::Brute;
	default: return EZombieKind::Walker;
	}
}

float URCZombieSpawner::PlayerHorizDistCm(const FVector& LocationUE) const
{
	// Player pawn 0 is the only protected target (solo mode disables the squad).
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		return FVector::Dist2D(LocationUE, Player->GetActorLocation());
	}
	return BIG_NUMBER; // no player pawn: nothing to protect
}

bool URCZombieSpawner::IsClearOfPlayer(const FVector& LocationUE) const
{
	// Hard floor shared by EVERY spawn path: the tunables can be misconfigured,
	// the floor cannot (15 m keeps a body out of melee/visual range).
	const float FloorR = FMath::Max(500.0f, HordeSpawnHardMinRadiusCm);
	return PlayerHorizDistCm(LocationUE) >= FloorR;
}

void URCZombieSpawner::HordeShotCapture()
{
	HordeShotHandle.Invalidate();
	UWorld* World = GetWorld();
	APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!World || !Player)
	{
		return;
	}
	// Nearest live zombie.
	ARCZombieCharacter* Nearest = nullptr;
	float BestDistSq = BIG_NUMBER;
	for (const FRCTrackedZombie& Entry : Tracked)
	{
		ARCZombieCharacter* Z = Entry.Zombie.Get();
		if (!Z || Entry.bDead)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(Z->GetActorLocation(), Player->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Nearest = Z;
		}
	}
	if (APlayerController* PC = Cast<APlayerController>(Player->GetController()))
	{
		const FVector EyeLoc = PC->PlayerCameraManager
			? PC->PlayerCameraManager->GetCameraLocation()
			: Player->GetActorLocation() + FVector(0.0f, 0.0f, 64.0f);
		const FVector Target = Nearest
			? Nearest->GetActorLocation() + FVector(0.0f, 0.0f, 40.0f)
			: Player->GetActorLocation() + Player->GetActorForwardVector() * 1000.0f;
		PC->SetControlRotation((Target - EyeLoc).Rotation());
		UE_LOG(LogRC, Log, TEXT("Horde: -RCHordeShot capture nearest=%s dist=%.1fm"),
			Nearest ? *Nearest->GetName() : TEXT("none"),
			Nearest ? FMath::Sqrt(BestDistSq) / 100.0f : -1.0f);
	}
	FScreenshotRequest::RequestScreenshot(TEXT("RCHorde"), false, false);
}

void URCZombieSpawner::ApplyHordeBudget(ARCZombieCharacter* Zombie, const FVector& PlayerLoc, bool bImmediate) const
{
	// Frame-cost budget for a 150-strong horde:
	//  - far zombies (>45 m) stop casting shadows,
	//  - far zombies tick at 20 Hz, very far (>70 m) at 10 Hz (actor + brain),
	//  - near zombies run every frame with shadows.
	if (!Zombie)
	{
		return;
	}
	const float DistCm = FVector::Dist(Zombie->GetActorLocation(), PlayerLoc);
	const bool bFar = DistCm > 4500.0f;
	const bool bVeryFar = DistCm > 7000.0f;
	const float Interval = bVeryFar ? 0.1f : (bFar ? 0.05f : 0.0f);
	Zombie->SetActorTickInterval(Interval);
	if (AController* C = Zombie->GetController())
	{
		// Brain tick feeds AddMovementInput, which CharacterMovement consumes
		// every frame: cap the brain throttle at 20 Hz (never 10 Hz) so a far
		// zombie still walks at close to its real speed instead of stuttering
		// one frame in ten.
		C->SetActorTickInterval(FMath::Min(Interval, 0.05f));
	}
	static const FName ShadowOffTag(TEXT("RC_HORDE_SHADOW_OFF"));
	const bool bShadowOff = Zombie->Tags.Contains(ShadowOffTag);
	if (bImmediate || bFar != bShadowOff)
	{
		TArray<USkinnedMeshComponent*> Meshes;
		Zombie->GetComponents(Meshes);
		for (USkinnedMeshComponent* Mesh : Meshes)
		{
			if (Mesh)
			{
				Mesh->SetCastShadow(!bFar);
			}
		}
		if (bFar)
		{
			Zombie->Tags.AddUnique(ShadowOffTag);
		}
		else
		{
			Zombie->Tags.Remove(ShadowOffTag);
		}
	}
}

ARCZombieCharacter* URCZombieSpawner::SpawnHordeZombie()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!Player)
	{
		return nullptr;
	}
	const FVector PlayerLoc = Player->GetActorLocation();
	const FVector ViewDir = Player->GetActorForwardVector();
	const EZombieKind Kind = HordeKindForIndex(HordeSpawnCounter);
	UClass* Class = ResolveZombieClass();
	if (!Class)
	{
		return nullptr;
	}
	// Ring radii: the HARD player floor is the real minimum, so a misconfigured
	// (tiny) HordeSpawnMinRadiusCm can never pull the ring into melee range.
	const float MinR = FMath::Max(FMath::Max(500.0f, HordeSpawnHardMinRadiusCm), HordeSpawnMinRadiusCm);
	const float MaxR = FMath::Max(MinR + 200.0f, HordeSpawnMaxRadiusCm);
	// Strict OPPOSITE-CONE bias: the wave must arrive from DIRECTLY opposite
	// the player's view -- no left/right flank, no front. Measured as
	// Dot(normalize(To), -ViewDir) where To = spawn - player (Z zeroed), so
	// 1.0 = exactly behind the player and 0.0 = perpendicular/side-on.
	// Relaxation ladder so a walled-in player cannot starve the wave:
	//   attempts  0-13 : within +/-45 deg of straight-behind (dot >= 0.7)
	//   attempts 14-19 : within +/-60 deg of straight-behind (dot >= 0.5)
	//   attempts 20-23 : full rear hemisphere only           (dot >  0.0)
	// Side/front (dot <= 0.0) is NEVER accepted on ANY attempt: the attempt
	// is rejected, and if the whole ladder fails SpawnHordeZombie returns null
	// and HordeTick retries on the next tick (existing behaviour).
	const int32 OppositeAttempts = 14;
	const int32 NarrowRearAttempts = 20;
	const float OppositeConeDot = 0.7f;   // cos(45 deg) off straight-behind
	const float NarrowRearConeDot = 0.5f; // cos(60 deg) off straight-behind
	const int32 MaxAttempts = 24;
	// Narrow floor trace band around the PLAYER's own storey: tracing from far
	// overhead would hit a roof above the candidate instead of the street.
	const float BandUpCm = 200.0f;
	const float BandDownCm = 800.0f;
	// Navmesh is PREFERRED, never required: count candidates the navmesh
	// rejected (missing/unbuilt runtime nav) but still place them directly.
	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		const float Angle = SpawnRng.FRand() * 2.0f * (float)PI;
		const float Radius = SpawnRng.FRandRange(MinR, MaxR);
		const float RefZ = PlayerLoc.Z;
		const FVector Raw(PlayerLoc.X + FMath::Cos(Angle) * Radius,
			PlayerLoc.Y + FMath::Sin(Angle) * Radius, RefZ);
		FHitResult FloorHit;
		FCollisionQueryParams FloorParams(FName(TEXT("RCHordeSpawnFloor")), false);
		if (!World->LineTraceSingleByChannel(FloorHit, Raw + FVector(0.0f, 0.0f, BandUpCm),
			Raw - FVector(0.0f, 0.0f, BandDownCm), ECC_WorldStatic, FloorParams)
			|| FloorHit.ImpactNormal.Z < 0.5f)
		{
			++HordeWaveRejectsGround; // No floor on the player's storey here.
			continue;
		}
		if (FMath::Abs(FloorHit.ImpactPoint.Z - RefZ) > 300.0f)
		{
			++HordeWaveRejectsGround; // Roof / other storey band: reject.
			continue;
		}
		// Candidate at floor altitude; the validator re-traces and stands the
		// capsule on the floor with clearance, so only the band matters here.
		const FVector Grounded = FloorHit.ImpactPoint;
		// Navmesh diagnostic only (never a rejection): a missing navmesh or a
		// projection that jumps off the candidate is counted, then ignored.
		if (NavSys)
		{
			FNavLocation Projected;
			if (!NavSys->ProjectPointToNavigation(Grounded + FVector(0.0f, 0.0f, 50.0f), Projected,
					FVector(300.0f, 300.0f, 300.0f))
				|| FVector::Dist2D(Projected.Location, Grounded) > 150.0f)
			{
				++HordeWaveRejectsNav;
			}
		}
		if (IsNearSafeZone(World, Grounded))
		{
			++HordeWaveRejectsOther; // Inside / beside the start safe zone.
			continue;
		}
		// Hard player floor on the RAW candidate too (cheap reject before the
		// validator runs, so a bad ring setting cannot even reach it).
		if (FVector::Dist2D(Grounded, PlayerLoc) < MinR)
		{
			++HordeWaveRejectsOther; // Too close to the player: reroll.
			continue;
		}
		// Strict OPPOSITE-CONE gate (see the ladder above): the spawn direction
		// must sit inside the cone centred on the direction exactly opposite
		// the player's view. Evaluated on the raw Grounded point (which is what
		// the ring was built from) AND re-checked on Validated below, since the
		// validator can nudge the point sideways.
		const float OppositeDot = [&]() -> float
		{
			FVector To = Grounded - PlayerLoc;
			To.Z = 0.0f;
			return FVector::DotProduct(To.GetSafeNormal(), -ViewDir);
		}();
		const float RequiredOppositeDot = (Attempt < OppositeAttempts)
			? OppositeConeDot
			: ((Attempt < NarrowRearAttempts) ? NarrowRearConeDot : 0.0f);
		if (OppositeDot <= RequiredOppositeDot)
		{
			// Side or front of the player (or outside the current cone): reroll.
			// dot <= 0.0 (perpendicular/side-on, or in front) is NEVER accepted,
			// on any attempt -- the wave comes from behind or it does not come.
			++HordeWaveRejectsOther;
			continue;
		}
		// Validator: ground stand-up + capsule overlap; nav preferred, not required.
		ERCSpawnReject Reason = ERCSpawnReject::None;
		FVector Validated;
		if (!ARCZombieCharacter::ValidateSpawnLocation(World, Grounded, Kind, Validated, FString(), &Reason))
		{
			if (Reason == ERCSpawnReject::Ground)
			{
				++HordeWaveRejectsGround;
			}
			else
			{
				++HordeWaveRejectsOverlap;
			}
			continue;
		}
		// The ring band MUST hold on the FINAL validated point, not the
		// candidate: the validator nudges up to ~3 m onto the navmesh, so a
		// 30 m candidate could arrive at 22 m and read as "spawned on me".
		const float DistCm = FVector::Dist2D(Validated, PlayerLoc);
		if (DistCm < MinR || DistCm < HordeSpawnHardMinRadiusCm || DistCm > MaxR * 1.25f)
		{
			++HordeWaveRejectsOther; // Nudge broke the ring band / floor.
			continue;
		}
		// The opposite-cone must also hold on the FINAL point: a navmesh nudge
		// of a couple of metres at short range can swing the bearing out of the
		// cone and turn a "behind" spawn into a side/flank spawn.
		{
			FVector ToValidated = Validated - PlayerLoc;
			ToValidated.Z = 0.0f;
			const float ValidatedOppositeDot =
				FVector::DotProduct(ToValidated.GetSafeNormal(), -ViewDir);
			if (ValidatedOppositeDot <= RequiredOppositeDot)
			{
				++HordeWaveRejectsOther; // Nudge swung the bearing out of the cone.
				continue;
			}
		}
		// Never spawn inside the start safe zone geometry volume.
		if (IsNearSafeZone(World, Validated))
		{
			++HordeWaveRejectsOther;
			continue;
		}
		// Validator placed the capsule on the floor; make sure the capsule
		// bottom is above it (the Z it returns is centre-at-floor + clearance).
		Validated.Z = FMath::Max(Validated.Z, Grounded.Z + 2.0f);
		// ---- ROOFTOP GATE (final validated point, after the navmesh nudge) ----
		// ProjectPointToNavigation returns the CLOSEST navmesh point regardless
		// of connectivity, and the city NavMeshBoundsVolume is 8 m tall from
		// the ground, so flat rooftops of low filler buildings hold real
		// navmesh polygons: the validator's nudge can land the capsule on one
		// and strand the zombie. Only a STREET-LEVEL final point is legal.
		{
			FString RoofWhy;
			if (!IsAtGroundLevel(World, Validated, &RoofWhy))
			{
				++HordeWaveRejectsRoof; // Roof / other storey: reroll.
				LogGroundReject(World, TEXT("wave"), Validated, RoofWhy);
				continue;
			}
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		// Face the player on spawn. A random yaw at 30 m behind the player
		// reads as a pop-in as the body turns; bAlwaysChase steers it anyway,
		// so starting it already aimed at the player costs nothing.
		const FVector ToPlayer = PlayerLoc - Validated;
		const float Yaw = (FMath::Abs(ToPlayer.X) + FMath::Abs(ToPlayer.Y)) > KINDA_SMALL_NUMBER
			? FMath::RadiansToDegrees(FMath::Atan2(ToPlayer.Y, ToPlayer.X))
			: SpawnRng.FRand() * 360.0f;
		// Per-wave verification telemetry: closest validated spawn this wave.
		const float SpawnDistM = DistCm / 100.0f;
		HordeWaveMinDistM = (HordeWaveMinDistM <= 0.0f)
			? SpawnDistM
			: FMath::Min(HordeWaveMinDistM, SpawnDistM);
		ARCZombieCharacter* Z = Cast<ARCZombieCharacter>(World->SpawnActor<ACharacter>(
			Class, Validated, FRotator(0.0f, Yaw, 0.0f), Params));
		if (!Z)
		{
			return nullptr;
		}
		Z->SetKind(Kind);
		Z->bAlwaysChase = true; // Permanent Chase on the player from spawn.
		Z->bPersistCorpse = false;
		Z->CorpseLifeSpan = FMath::Max(0.5f, HordeCorpseLifeSpan);
		Z->Tags.AddUnique(FName(TEXT("HORDE_WAVE")));
		Z->OnDestroyed.AddUniqueDynamic(this, &URCZombieSpawner::HandleZombieDestroyed);
		FRCTrackedZombie Entry;
		Entry.Zombie = Z;
		Entry.HordeId = FName(TEXT("HORDE_WAVE"));
		Tracked.Add(Entry);
		++TotalSpawned;
		++HordeSpawnCounter;
		ApplyHordeBudget(Z, PlayerLoc, true);
		LogSpawnProximity(World, TEXT("wave"), Kind, Z->GetActorLocation());
		return Z;
	}
	return nullptr;
}

void URCZombieSpawner::HordeTick()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	ReconcileTracked();
	const float Step = FMath::Max(0.05f, HordeSpawnInterval);
	APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	const FVector PlayerLoc = Player ? Player->GetActorLocation() : FVector::ZeroVector;

	// ---- Wave schedule: every HordeWaveInterval seconds, up to the alive cap ----
	const float Now = World->GetTimeSeconds();
	const float Interval = FMath::Max(1.0f, HordeWaveInterval);
	if (!bHordeVictory && HordeWaveInterval > 0.0f && Now >= HordeNextWaveTime)
	{
		// Advance the anchor by whole intervals so a long hitch can never
		// produce a burst of backlogged waves (the old step-accumulator drifted
		// with the driver timer and counted far too many waves).
		HordeNextWaveTime += Interval;
		while (HordeNextWaveTime <= Now)
		{
			HordeNextWaveTime += Interval;
		}
		++HordeWaveIndex;
		const int32 Alive = CountAlive();
		const int32 Room = FMath::Max(0, MaxAliveHorde - Alive - PendingHordeSpawns);
		const int32 ToSpawn = FMath::Min(HordeWaveSize, Room);
		PendingHordeSpawns += ToSpawn;
		// Fresh per-wave gate diagnostics (logged once per wave).
		HordeWaveRejectsNav = 0;
		HordeWaveRejectsOverlap = 0;
		HordeWaveRejectsGround = 0;
		HordeWaveRejectsOther = 0;
		HordeWaveRejectsRoof = 0;
		HordeWaveMinDistM = 0.0f; // closest validated spawn of THIS wave
		bHordeRejectLogPending = true;
		UE_LOG(LogRC, Log, TEXT("Horde: wave %d queued=%d alive=%d cap=%d next_in=%.1fs"),
			HordeWaveIndex, ToSpawn, Alive, MaxAliveHorde, Interval);
	}

	// ---- Batched spawn (never 100 in one frame) ----
	if (PendingHordeSpawns > 0 && !bHordeVictory)
	{
		const int32 Batch = FMath::Max(1, HordeBatchPerTick);
		for (int32 i = 0; i < Batch && PendingHordeSpawns > 0; ++i)
		{
			if (CountAlive() >= MaxAliveHorde)
			{
				PendingHordeSpawns = 0; // Cap reached: drop the rest of the wave.
				break;
			}
			// Only consume a queue slot when a body actually spawned; a failed
			// attempt retries next tick so a hard spawn area cannot silently
			// burn the whole wave.
			if (SpawnHordeZombie())
			{
				--PendingHordeSpawns;
			}
			else
			{
				break; // Area is full/blocked right now: try again next tick.
			}
		}
	}

	// ---- Per-zombie budget refresh (tick thinning + shadow distance) ----
	if (Player)
	{
		for (FRCTrackedZombie& Entry : Tracked)
		{
			if (Entry.bDead)
			{
				continue;
			}
			if (ARCZombieCharacter* Z = Entry.Zombie.Get())
			{
				ApplyHordeBudget(Z, PlayerLoc, false);
			}
		}
	}
	// Safe-zone sanctuary telemetry: while the player stands inside a safe zone
	// the AI target gate (ARCZombieAIController::IsValidTarget) drops the player,
	// so the horde can approach but never acquire/attack. Surface that in the
	// log so "nearest_m stays large / playerHP stays 100" is self-explanatory.
	const bool bPlayerSafe = Player && ARCSafeZone::IsSafeFromZombies(Player);

	// ---- 5 s status log (+ attack telemetry: nearest / close / moving / HP) ----
	HordeLogTimer += Step;
	const bool bLogNow = HordeLogTimer >= 5.0f;
	if (bLogNow && Player)
	{
		float NearestM = BIG_NUMBER;
		int32 Within5m = 0;
		int32 Moving = 0;
		// Mean / max horizontal speed of ALL live walkers and ALL live wolves
		// (single-sample readings hid the real behaviour: one far, tick-thinned
		// zombie fixed the number at the 1.1 m/s wander gait).
		double WalkerSpeedSum = 0.0;
		double WolfSpeedSum = 0.0;
		float WalkerSpeedMax = 0.0f;
		float WolfSpeedMax = 0.0f;
		int32 WalkerCount = 0;
		int32 WolfCount = 0;
		int32 WalkerChasing = 0;
		int32 WolfChasing = 0;
		for (const FRCTrackedZombie& Entry : Tracked)
		{
			ARCZombieCharacter* Z = Entry.Zombie.Get();
			if (!Z || Entry.bDead)
			{
				continue;
			}
			const float DistCm = FVector::Dist(Z->GetActorLocation(), PlayerLoc);
			NearestM = FMath::Min(NearestM, DistCm / 100.0f);
			if (DistCm <= 500.0f)
			{
				++Within5m;
			}
			const float SpeedMps = Z->GetVelocity().Size2D() / 100.0f;
			if (SpeedMps > 0.5f)
			{
				++Moving;
			}
			const bool bWolf = Z->ZombieKind == EZombieKind::Wolf;
			// "fast" now means "moving at chase speed": the per-kind chase
			// speeds are 7.25 (Walker) .. 13.05 (Wolf) m/s, so the old 8/12
			// thresholds were above the new slowest chasers and would report
			// zero rushing zombies during a full alarm rush.
			if (bWolf)
			{
				WolfSpeedSum += SpeedMps;
				WolfSpeedMax = FMath::Max(WolfSpeedMax, SpeedMps);
				++WolfCount;
				if (SpeedMps > 6.5f)
				{
					++WolfChasing;
				}
			}
			else
			{
				WalkerSpeedSum += SpeedMps;
				WalkerSpeedMax = FMath::Max(WalkerSpeedMax, SpeedMps);
				++WalkerCount;
				if (SpeedMps > 3.0f)
				{
					++WalkerChasing;
				}
			}
		}
		const float PlayerHP = [&]() -> float
		{
			if (const ARCPlayerCharacter* PC = Cast<ARCPlayerCharacter>(Player))
			{
				return PC->Health;
			}
			return -1.0f;
		}();
		const float NearestOut = NearestM >= BIG_NUMBER * 0.5f ? -1.0f : NearestM;
		const float WalkerMean = WalkerCount > 0 ? (float)(WalkerSpeedSum / WalkerCount) : -1.0f;
		const float WolfMean = WolfCount > 0 ? (float)(WolfSpeedSum / WolfCount) : -1.0f;
		const float Fps = 1.0f / FMath::Max(1.0e-3f, World->GetDeltaSeconds());
		UE_LOG(LogRC, Log,
			TEXT("Horde: alive=%d spawned=%d killed=%d fps=%.0f nearest_m=%.1f within5m=%d moving=%d playerHP=%.0f walker_mean=%.2f walker_max=%.2f walker_fast=%d/%d wolf_mean=%.2f wolf_max=%.2f wolf_fast=%d/%d playerSafe=%d alarm=%d"),
			CountAlive(), TotalSpawned, TotalKilled, Fps,
			NearestOut, Within5m, Moving, PlayerHP,
			WalkerMean, WalkerSpeedMax, WalkerChasing, WalkerCount,
			WolfMean, WolfSpeedMax, WolfChasing, WolfCount,
			bPlayerSafe ? 1 : 0, bHordeAlarmRaised ? 1 : 0);
	}

	// ---- Per-wave gate diagnostics (once per wave the queue empties) ----
	if (PendingHordeSpawns == 0 && bHordeRejectLogPending)
	{
		bHordeRejectLogPending = false;
		const bool bNavExists = UNavigationSystemV1::GetCurrent(World) != nullptr;
		// min_dist_m proves the ring floor from the log alone: it is the closest
		// horizontal distance of ANY validated spawn this wave (0.0 = the wave
		// produced no spawn at all, so nothing could be close).
		const float MinDistM = HordeWaveMinDistM > 0.0f ? HordeWaveMinDistM : -1.0f;
		UE_LOG(LogRC, Log,
			TEXT("Horde: rejects nav=%d overlap=%d ground=%d other=%d roof=%d navmesh=%d wave=%d spawned=%d min_dist_m=%.1f"),
			HordeWaveRejectsNav, HordeWaveRejectsOverlap, HordeWaveRejectsGround,
			HordeWaveRejectsOther, HordeWaveRejectsRoof, bNavExists ? 1 : 0,
			HordeWaveIndex, TotalSpawned, MinDistM);
	}

	if (bLogNow)
	{
		HordeLogTimer = 0.0f;
		if (!Player)
		{
			const float Fps = 1.0f / FMath::Max(1.0e-3f, World->GetDeltaSeconds());
			UE_LOG(LogRC, Log, TEXT("Horde: alive=%d spawned=%d killed=%d fps=%.0f nearest_m=-1.0 within5m=0 moving=0 playerHP=-1 walker_mean=-1.00 walker_max=-1.00 walker_fast=0/0 wolf_mean=-1.00 wolf_max=-1.00 wolf_fast=0/0 playerSafe=0"),
				CountAlive(), TotalSpawned, TotalKilled, Fps);
		}
	}
	BroadcastCounts(false);
}
