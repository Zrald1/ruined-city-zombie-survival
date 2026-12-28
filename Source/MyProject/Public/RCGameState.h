// Ruined City replicated run state (Stage 1). Written by ARCGameMode on authority,
// read by HUD/AI on all machines. S3 feeds casualty/objective/checkpoint updates.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "RCGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRCGameStateObjectiveIndexChanged, int32, NewObjectiveIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRCGameStateSurvivorsChanged, int32, NewSurvivorsAlive);

/** Replicated run state: objective position, solo survivor state, checkpoint flag. */
UCLASS()
class MYPROJECT_API ARCGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ARCGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Index into the gated objective chain (0 = OBJ1 Power Key ...). Advanced by RCGameMode. */
	UPROPERTY(ReplicatedUsing = OnRep_CurrentObjectiveIndex, BlueprintReadOnly, Category = "RC|Run")
	int32 CurrentObjectiveIndex;

	/** Survivors alive of 1 (solo player; no companion squad). */
	UPROPERTY(ReplicatedUsing = OnRep_SurvivorsAlive, BlueprintReadOnly, Category = "RC|Run")
	int32 SurvivorsAlive;

	/** True once the D2 Metro Bunker checkpoint is reached (post-D2 respawn rule). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "RC|Run")
	bool bCheckpointReached;

	/** Authority-only setters (called by game mode / S3 systems). */
	UFUNCTION(BlueprintCallable, Category = "RC|Run")
	void SetCurrentObjective(int32 NewIndex);

	UFUNCTION(BlueprintCallable, Category = "RC|Run")
	void SetSurvivorsAlive(int32 NewCount);

	UFUNCTION(BlueprintCallable, Category = "RC|Run")
	void SetCheckpointReached(bool bReached);

	UFUNCTION(BlueprintPure, Category = "RC|Run")
	int32 GetCurrentObjectiveIndex() const { return CurrentObjectiveIndex; }

	UFUNCTION(BlueprintPure, Category = "RC|Run")
	int32 GetSurvivorsAlive() const { return SurvivorsAlive; }

	UFUNCTION(BlueprintPure, Category = "RC|Run")
	bool HasReachedCheckpoint() const { return bCheckpointReached; }

	/** S5 HUD binds these (fired on clients via OnRep, and on the server at set time). */
	UPROPERTY(BlueprintAssignable, Category = "RC|HUD")
	FRCGameStateObjectiveIndexChanged OnObjectiveIndexChanged;

	UPROPERTY(BlueprintAssignable, Category = "RC|HUD")
	FRCGameStateSurvivorsChanged OnSurvivorsChanged;

protected:
	UFUNCTION()
	void OnRep_CurrentObjectiveIndex();

	UFUNCTION()
	void OnRep_SurvivorsAlive();
};
