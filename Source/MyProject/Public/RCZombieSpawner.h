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

protected:
	/** OnDestroyed backstop (bound per zombie; see header contract note). */
	UFUNCTION()
	void HandleZombieDestroyed(AActor* DestroyedActor);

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
	int32 CountAlive() const;
	int32 CountAliveForHorde(FName HordeId) const;
	void BroadcastCounts(bool bForce);
};
