// Ruined City game mode shell (Stage 1). Authority-side rules live here;
// S3 overrides/extends the objective + run-rule hooks, S5 binds the HUD delegates.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RCGameMode.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRCGameModeObjectiveChanged, int32, ObjectiveId, FText, ObjectiveLabel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRCGameModeHUDToast, const FText&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRCGameModePlayerDied, AController*, DeadController);

/**
 * Authority-only match rules for Level 1: Ruined City.
 * Owns the gated objective chain position (via ARCGameState), death/respawn flow,
 * and the server-side HUD toast fan-out. Single-player: server == local.
 */
UCLASS()
class MYPROJECT_API ARCGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARCGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	// ---- S3 objective hooks (gated chain OBJ1 -> OBJ2 -> OBJ3 -> Checkpoint -> OBJ4 -> Exit) ----

	/** Called when an objective completes; advances replicated run state + notifies HUD. S3 may override. */
	UFUNCTION(BlueprintCallable, Category = "RC|Objectives")
	virtual void NotifyObjectiveCompleted(int32 ObjectiveId);

	/** Gated-chain rule; S3 overrides with per-objective data. Base: id <= current index. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Objectives")
	virtual bool IsObjectiveUnlocked(int32 ObjectiveId) const;

	/** Display label for an objective id. S3 overrides with spec labels. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Objectives")
	virtual FText GetObjectiveLabel(int32 ObjectiveId) const;

	/** Broadcast on every objective advance. S5 HUD binds. */
	UPROPERTY(BlueprintAssignable, Category = "RC|Objectives")
	FRCGameModeObjectiveChanged OnObjectiveChanged;

	// ---- Run rules: death / respawn (hardcore reset filled in by S3) ----

	/** Authority entry point when the player dies. S3 binds OnPlayerDied for reset/checkpoint rules. */
	UFUNCTION(BlueprintCallable, Category = "RC|Run")
	virtual void HandlePlayerDeath(AController* DeadController);

	/** Respawn through the standard player-start flow. */
	UFUNCTION(BlueprintCallable, Category = "RC|Run")
	virtual void RequestRespawn(AController* Controller);

	UPROPERTY(BlueprintAssignable, Category = "RC|Run")
	FRCGameModePlayerDied OnPlayerDied;

	// ---- S5 HUD hooks ----

	/** Server-side toast: notifies local listeners + forwards to every RC player controller. */
	UFUNCTION(BlueprintCallable, Category = "RC|HUD")
	virtual void ShowHUDToast(const FText& Message);

	UPROPERTY(BlueprintAssignable, Category = "RC|HUD")
	FRCGameModeHUDToast OnHUDToast;

private:
	/** Time-loop rule: on death the whole battlefield reloads (full reset). */
	void RestartLoopBattlefield();
	FTimerHandle LoopRestartTimer;
	float LoopRestartDelay = 2.4f;

	/** S3: spawn the manager actors the level did not place. */
	void SpawnRunManagers();
	/** Progress-driven sunset/moonrise director (RCDayNightCycle). */
	void SpawnDayNightCycle();
	/** S3: spawn the START_CRASH + PLAZA_SHELTER checkpoint triggers. */
	void SpawnCheckpointTriggers();
	/** S4: spawn the 7 Level-1 traps at the frozen coach-contract anchors. */
	void SpawnTraps();
};
