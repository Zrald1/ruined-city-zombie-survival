// Ruined City -- zombie horde spawner (Stage 2; cites stages/stage-2.md).
// UWorldSubsystem: reads Content/RuinedCity/Layout/Hordes.csv at world BeginPlay
// via FFileHelper (same pattern as the URCBalanceData loader: Content path plus a
// packaged-build fallback), spawns ARCZombieCharacter populations at marker/home
// cells with ground snap, tracks alive counts for HUD/objectives, and applies
// gentle distance culling plus a pristine-reserve pool and a difficulty count scale.
//
// Sibling contract (zombie-core owns RCZombieCharacter.h/.cpp): the zombie death
// path (including S4 trap kills via TakeDamage) must call NotifyZombieKilled(this)
// before ragdoll persist or Destroy so the HUD count stays exact. As a backstop,
// the spawner also binds each zombie's OnDestroyed and sweeps stale entries on
// every cull tick, so unreported destroys are still counted (never double counted).
#pragma once

#include "CoreMinimal.h"
#include "RCHordeMarker.h"
#include "RCZombieCharacter.h" // EZombieKind + ValidateSpawnLocation/GetKindCapsuleSize.
#include "Subsystems/WorldSubsystem.h"
#include "RCZombieSpawner.generated.h"

class ACharacter;
class ARCZombieCharacter;
class USoundWave;

/** HUD/objectives feed: alive + totals. Broadcast only when a value changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRCZombieCountsChanged,
	int32, AliveCount, int32, TotalSpawned, int32, TotalKilled);

/** One parsed Hordes.csv row (Schema.md: id,district,home_cx,home_cz,wander_r,count,notes). */
USTRUCT(BlueprintType)
struct FRCHordeSpawnRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	FName HordeId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	FName District = NAME_None;

	/** Home cell X in three.js meters (east+). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	float HomeCx = 0.0f;

	/** Home cell Z in three.js meters (south+). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	float HomeCz = 0.0f;

	/** Scatter/wander radius in meters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	float WanderRadius = 20.0f;

	/** Zombies to populate (pre difficulty scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	int32 Count = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	FString Notes;

	/** Row home converted to UE coords (frozen S1 mapping, cm). */
	FVector GetHomeUE(float HeightCm = 100.0f) const
	{
		return ARCHordeMarker::ThreeToUELocation(HomeCx, HomeCz, HeightCm);
	}
};

/** Live tracking entry for one spawned zombie (plain struct: no reflection). */
struct FRCTrackedZombie
{
	TWeakObjectPtr<ARCZombieCharacter> Zombie;
	FName HordeId = NAME_None;
	bool bCulled = false;
	bool bDead = false;
};

/**
 * World subsystem that populates the Level 1 horde from Hordes.csv + markers.
 * Spawn happens in OnWorldBeginPlay (game worlds only); CSV load mirrors the
 * URCBalanceData loader. Culling is gentle by design: large radius, hysteresis,
 * half-second ticks, pawn-level hide/disable only (never destroys, never culls dead).
 */
UCLASS()
class MYPROJECT_API URCZombieSpawner : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Fetch the spawner for a world (null outside game worlds). */
	static URCZombieSpawner* Get(const UWorld* World);

	/**
	 * Near-spawn telemetry, ONE helper shared by EVERY zombie spawn path
	 * (wave / marker / pool / defense / throw / thrower). Computes the
	 * horizontal distance to player pawn 0 and logs
	 *   ZombieSpawn: path=%s kind=%d dist_m=%.1f
	 * ONLY when that distance is under 25 m; silent otherwise, so the common
	 * case costs one subtract and one compare. Static + world-parameterised so
	 * ARCSpawnDirector and URCThrowerSubsystem can call it without resolving
	 * the spawner subsystem.
	 */
	static void LogSpawnProximity(const UWorld* World, const TCHAR* Path, EZombieKind Kind,
		const FVector& Location);

	/**
	 * STREET-LEVEL SPAWN GATE (rooftop guard), shared by EVERY zombie spawn
	 * path (horde wave, CSV/marker scatter + home, pooled re-acquire, defense
	 * wave, thrown-zombie landing). ProjectPointToNavigation returns the
	 * CLOSEST navmesh point regardless of connectivity, and the city's
	 * NavMeshBoundsVolume is 8 m tall from the ground, so a flat rooftop of a
	 * low filler building holds real navmesh polygons: a ground candidate next
	 * to such a building can snap UP onto its roof and strand the zombie.
	 *
	 * Returns true only when the point is on STREET level:
	 *   - a downward trace (from 50 cm above the point, 400 cm reach) hits a
	 *     walkable floor (ImpactNormal.Z >= 0.5),
	 *   - the floor is within +/-150 cm of z = 0 (the city plane is flat z=0,
	 *     roads are thin slabs at z~5 cm, so nothing legal is higher), and
	 *   - the floor actor is not building geometry (RC_Building_* /
	 *     RC_Landmark_* name or label, or a mesh under
	 *     /Game/RuinedCity/Buildings/ outside .../Enterable/, whose ground
	 *     floor is a legal street-level interior).
	 *
	 * OutWhy (optional) receives a short reason token for telemetry.
	 * Accepts a capsule CENTRE or a floor point: the trace finds the floor
	 * below either. Rooftop THROWER pawns are exempt (they belong on roofs).
	 */
	static bool IsAtGroundLevel(const UWorld* World, const FVector& LocationUE,
		FString* OutWhy = nullptr);

	/**
	 * Rate-limited roof-reject telemetry, LogSpawnProximity style:
	 *   ZombieSpawn: path=%s roof_reject=1 z=%.0f dist_m=%.1f why=%s suppressed=%d
	 * Logs at most one line per second per path so a fully blocked summon area
	 * cannot flood the log, and reports how many lines were suppressed.
	 */
	static void LogGroundReject(const UWorld* World, const TCHAR* Path,
		const FVector& LocationUE, const FString& Why);

	/** Absolute editor path of the canonical Hordes.csv (ProjectContentDir-based). */
	UFUNCTION(BlueprintCallable, Category = "RC|Horde")
	static FString GetDefaultHordesPath();

	/**
	 * Zombie class to spawn. Must be an ARCZombieCharacter subclass (sibling-owned
	 * RCZombieCharacter.h/.cpp). Null (default) = ARCZombieCharacter itself.
	 * Kept typed as ACharacter so Blueprint/existing call sites stay unchanged;
	 * RCZombieCharacter.h is included above for EZombieKind and the shared spawn
	 * validator (ARCZombieCharacter::ValidateSpawnLocation).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	TSubclassOf<ACharacter> ZombieClass;

	/**
	 * Difficulty count-scale hook (S5 balance): live zombies per horde =
	 * Round(Count * DifficultyCountScale). Raising it mid-run tops hordes up;
	 * lowering it never kills live zombies (it applies to future spawns).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float DifficultyCountScale = 1.0f;

	/** Distance culling master switch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	bool bCullEnabled = false;

	/** Cull zombies farther than this from the player pawn (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "1000.0"))
	float CullDistanceCm = 15000.0f;

	/** Un-cull only inside CullDistanceCm - CullHysteresisCm (anti-flicker, cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.0"))
	float CullHysteresisCm = 2000.0f;

	/** Cull/reconcile tick interval in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.1"))
	float CullInterval = 0.5f;

	/** Pristine reserve pool pre-spawned hidden at BeginPlay (one-way reserve). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0"))
	int32 PrewarmPoolSize = 0;

	/** Ground-snap trace reach above the scatter point (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "100.0"))
	float GroundTraceUpCm = 2500.0f;

	/** Ground-snap trace reach below the scatter point (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "100.0"))
	float GroundTraceDownCm = 6000.0f;

	/** Spawn lift above snapped ground so characters settle instead of clipping (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.0"))
	float SpawnLiftCm = 120.0f;

	/** Navmesh projection extent for spawn validation (cm, cubic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "50.0"))
	float NavProjectExtentCm = 300.0f;

	/** HUD/objectives bind here (S5 widgets, S3 objective checks). */
	UPROPERTY(BlueprintAssignable, Category = "RC|Horde")
	FOnRCZombieCountsChanged OnZombieCountsChanged;

	/** Live zombies right now (sweeps tracking; cheap at horde scale). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	int32 GetAliveCount() const;

	/** Zombies introduced into play so far (pool prewarms excluded until acquired). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	int32 GetTotalSpawned() const { return TotalSpawned; }

	/** Zombies confirmed dead so far (notified + destroyed + reconciled). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	int32 GetTotalKilled() const { return TotalKilled; }

	/** Parsed horde rows (CSV rows plus synthesized marker-only rows). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	TArray<FRCHordeSpawnRow> GetHordeRows() const { return HordeRows; }

	/** Number of hordes populated (or to be populated) this run. */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	int32 GetHordeCount() const { return HordeRows.Num(); }

	/** Live zombie pawns (for debug widgets / S4 trap queries). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	TArray<ACharacter*> GetLiveZombies() const;

	/** Live zombies of one horde (HordeId tag match; empty array if unknown id). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	TArray<ACharacter*> GetZombiesForHorde(FName HordeId) const;

	/** Base count through the difficulty hook (rounded, never negative). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	int32 GetScaledCount(int32 BaseCount) const;

	/** Difficulty hook setter: clamps 0..4 and tops live hordes up on increase. */
	UFUNCTION(BlueprintCallable, Category = "RC|Horde")
	virtual void SetDifficultyCountScale(float NewScale);

	/**
	 * Sibling/BP death report. Call from ARCZombieCharacter's death path (and any
	 * instant-kill trap path that keeps the corpse) before ragdoll or Destroy.
	 */
	UFUNCTION(BlueprintCallable, Category = "RC|Horde")
	void NotifyZombieKilled(AActor* DeadZombie);

	/**
	 * Spawn ExtraCount more zombies at a horde's resolved home (pool-first).
	 * Returns the number actually spawned (0 for unknown id / non-positive count).
	 */
	UFUNCTION(BlueprintCallable, Category = "RC|Horde")
	int32 ReinforceHorde(FName HordeId, int32 ExtraCount);

	/**
	 * Reload rows from disk without spawning (editor/debug helper). Live hordes
	 * are untouched; row-home fallback covers future spawns until regened.
	 */
	UFUNCTION(BlueprintCallable, Category = "RC|Horde")
	bool ReloadHordesCSV();

public:
	// ---- Endless running horde (every 10 s: 100 zombies, hard alive cap) ----
	/** Hard cap on live zombies (frame-rate guard, tunable). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "1"))
	int32 MaxAliveHorde = 150;
	/** Zombies requested per wave (capped by MaxAliveHorde - alive). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "1"))
	int32 HordeWaveSize = 100;
	/** Seconds between waves (first wave fires one interval after start). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "1.0"))
	float HordeWaveInterval = 10.0f;
	/** Kills needed to win the run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "1"))
	int32 HordeKillTarget = 10000;
	/** Nearest/farthest spawn ring radius around the player (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "500.0"))
	float HordeSpawnMinRadiusCm = 3000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "1000.0"))
	float HordeSpawnMaxRadiusCm = 8000.0f;
	/** Horde wave bodies spawn in small batches on this cadence (anti-hitch). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.05"))
	float HordeSpawnInterval = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "1"))
	int32 HordeBatchPerTick = 6;
	/** Corpse cleanup time for horde zombies (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.5"))
	float HordeCorpseLifeSpan = 5.0f;
	/** Fraction of each wave that are wolves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HordeWolfFraction = 0.2f;
	/** Safe-zone clearance for horde spawns (cm beyond the zone box). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.0"))
	float HordeSafeZoneMarginCm = 400.0f;
	/**
	 * Hard player-clearance floor (cm, horizontal) that NO spawn path may
	 * violate: horde wave ring (it is also the ring's own minimum radius),
	 * validator nudges, CSV/marker scatter, the home last resort and the
	 * pooled re-acquire teleport. 15 m keeps a zombie out of melee/visual
	 * range even when the tunables above are misconfigured or every candidate
	 * has to be nudged onto the navmesh.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "1000.0"))
	float HordeSpawnHardMinRadiusCm = 1500.0f;

	/** True once the kill target has been reached (spawning stops, HUD banner). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	bool IsHordeVictory() const { return bHordeVictory; }

	/** Kills required to win (for the HUD counter). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	int32 GetHordeKillTarget() const { return HordeKillTarget; }

	/** Zombies still queued from the current wave. */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	int32 GetPendingHordeSpawns() const { return PendingHordeSpawns; }

	// ---- Stealth phase + global horde alarm ----
	/**
	 * Stealth-then-alarm contract. Every spawner-owned zombie is a horde member
	 * (bAlwaysChase). Until the alarm is raised they are in the SNEAK phase:
	 * they wander near their home and only acquire the player through real
	 * sight (range + facing cone + unobstructed line trace). The FIRST zombie
	 * that genuinely sees the player calls RaiseHordeAlarm(); from that moment
	 * EVERY alive horde member permanently chases (the brain's
	 * TickPermanentChase rush), including zombies spawned later.
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	bool IsHordeAlarmed() const { return bHordeAlarmRaised; }

	/**
	 * Raise the global horde alarm (latches for the run; ignored when already
	 * raised, so exactly one sound is ever played). SpotterKind picks the
	 * sound: Wolf -> sfx_wolf_howl, any humanoid -> sfx_horde_alert. Location
	 * is the spotter's position (logged; the cue itself plays 2D so it is
	 * always fully audible wherever the player is).
	 */
	UFUNCTION(BlueprintCallable, Category = "RC|Horde")
	void RaiseHordeAlarm(EZombieKind SpotterKind, const FVector& Location);

	/** Loudness of the 2D alarm cue (the user asked for a LOUD alarm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float HordeAlarmVolume = 1.6f;

protected:
	/** OnDestroyed backstop (bound per zombie; see header contract note). */
	UFUNCTION()
	void HandleZombieDestroyed(AActor* DestroyedActor);
	// (kept protected; horde tunables above are public for HUD/BP readers)

private:
	UPROPERTY()
	TArray<FRCHordeSpawnRow> HordeRows;

	TArray<FRCTrackedZombie> Tracked;
	TArray<TWeakObjectPtr<ARCZombieCharacter>> ReservePool;
	TMap<FName, int32> SpawnedPerHorde;
	TMap<FName, FVector> HordeHomes;

	int32 TotalSpawned = 0;
	int32 TotalKilled = 0;
	bool bHasSpawned = false;

	int32 LastBroadcastAlive = -1;
	int32 LastBroadcastSpawned = -1;
	int32 LastBroadcastKilled = -1;

	/** Global horde alarm (latched true for the run once raised). */
	bool bHordeAlarmRaised = false;
	/** Lazily loaded alarm cues (kept referenced so GC cannot collect them). */
	UPROPERTY()
	TObjectPtr<USoundWave> HordeAlertWave = nullptr;
	UPROPERTY()
	TObjectPtr<USoundWave> WolfHowlWave = nullptr;

	FTimerHandle CullTimerHandle;
	FRandomStream SpawnRng;

	/** Load canonical CSV (plus packaged fallback); false only if no file found. */
	bool LoadHordesFromDefaultCSV();
	bool LoadHordesFromCSV(const FString& AbsolutePath, FString& OutError, TArray<FRCHordeSpawnRow>& OutRows);
	static FString CellByName(const TArray<FString>& Cells, const TArray<FString>& Header, const FString& Name, const FString& Default);
	static void SplitCSVLine(const FString& Line, TArray<FString>& OutCells);

	void CollectMarkers(TArray<ARCHordeMarker*>& OutMarkers) const;
	void ResolveHordeHomes(const TArray<ARCHordeMarker*>& Markers);
	void PrewarmPool(UWorld* World);
	void SpawnAllHordes(UWorld* World);
	int32 SpawnHordeInternal(UWorld* World, const FRCHordeSpawnRow& Row, int32 DesiredCount);
	ARCZombieCharacter* SpawnOneZombie(UWorld* World, const FRCHordeSpawnRow& Row, const FVector& HomeUE);
	ARCZombieCharacter* AcquireFromPool(const FVector& SpawnLoc, float YawDeg);
	FVector SnapToGround(UWorld* World, const FVector& ApproxUE, bool bProjectToNavigation = true) const;
	/** Find a validated spawn point for Kind: scattered candidates snapped to
	 *  ground, then run through ARCZombieCharacter::ValidateSpawnLocation (nav
	 *  projection with the sane-delta rule + WorldStatic capsule overlap).
	 *  Returns false when no candidate is safe: the caller must SKIP the spawn. */
	bool FindClearSpawnLocation(UWorld* World, const FRCHordeSpawnRow& Row, const FVector& HomeUE,
		EZombieKind Kind, FVector& OutLocation);
	/** Roster rotation used by the horde spawner (Runner/Walker/Brute/Wolf). */
	static EZombieKind KindForSpawnIndex(int32 SpawnIndex);
	bool IsSpawnLocationClear(UWorld* World, const FVector& LocationUE, EZombieKind Kind) const;
	UClass* ResolveZombieClass() const;

	void CullTick();
	void SetCulled(FRCTrackedZombie& Entry, bool bCulled);
	void MarkDead(AActor* DeadZombie);

	// ---- Endless horde internals ----
	/** Periodic driver: wave timer, batched spawning, reconcile, 5 s log. */
	void HordeTick();
	/** Reconcile tracked entries against destroyed/dead zombies (counts once). */
	void ReconcileTracked();
	/** Try to spawn one horde zombie 30-80 m from the player, out of view. */
	ARCZombieCharacter* SpawnHordeZombie();
	/** True when a point is inside/too close to any safe zone. */
	bool IsNearSafeZone(UWorld* World, const FVector& Point) const;
	/** Horizontal (XY) distance from a point to player pawn 0, cm
	 *  (BIG_NUMBER when there is no player pawn). */
	float PlayerHorizDistCm(const FVector& LocationUE) const;
	/** Hard player-clearance floor gate: true when the point is at least
	 *  HordeSpawnHardMinRadiusCm (horizontal) away from the player. Shared by
	 *  every spawn path (horde ring, scatter, home resort, pool re-acquire). */
	bool IsClearOfPlayer(const FVector& LocationUE) const;
	/** Mix kind for a horde spawn index (wolves ~HordeWolfFraction). */
	EZombieKind HordeKindForIndex(int32 Index) const;
	/** Apply the per-zombie frame-cost budget (distance shadow off / tick thinning). */
	void ApplyHordeBudget(ARCZombieCharacter* Zombie, const FVector& PlayerLoc, bool bImmediate) const;

	/** -RCHordeShot: 45 s after start, aim the view at the nearest zombie and
	 *  request FScreenshotRequest("RCHorde"). */
	void HordeShotCapture();
	FTimerHandle HordeShotHandle;

	FTimerHandle HordeTimerHandle;
	int32 PendingHordeSpawns = 0;
	int32 HordeSpawnCounter = 0;
	int32 HordeWaveIndex = 0;
	/** World-seconds timestamp of the next wave (interval is wall-clock, never
	 *  drift-accumulated by the driver timer's step). */
	float HordeNextWaveTime = 0.0f;
	float HordeLogTimer = 0.0f;
	/** Per-wave spawn-attempt reject counters (logged once per wave). */
	int32 HordeWaveRejectsNav = 0;
	int32 HordeWaveRejectsOverlap = 0;
	int32 HordeWaveRejectsGround = 0;
	int32 HordeWaveRejectsOther = 0;
	/** Roof / off-street-level rejects (IsAtGroundLevel): a candidate whose
	 *  FINAL validated point sits on a building roof (the navmesh-projection
	 *  island bug) or anywhere above street level. Logged per wave as roof=NN. */
	int32 HordeWaveRejectsRoof = 0;
	/** Closest horizontal distance (m) of any validated horde spawn this wave;
	 *  0.0 = nothing spawned yet. Logged with the per-wave reject tally so
	 *  "never closer than 15 m" is verifiable from the log alone. */
	float HordeWaveMinDistM = 0.0f;
	/** True while a wave's reject tally has not been logged yet. */
	bool bHordeRejectLogPending = false;
	bool bHordeVictory = false;
	bool bHordeLoggedVictory = false;
	int32 CountAlive() const;
	int32 CountAliveForHorde(FName HordeId) const;
	void BroadcastCounts(bool bForce);
};
