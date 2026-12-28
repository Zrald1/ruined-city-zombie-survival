// Ruined City -- data-table-driven objective chain (Stage 3, solo-authored).
// The chain lives ONLY in DT_Objectives (imported from Objectives.csv at S5);
// no code per objective. Row kinds: reach (arrival), kill (HordeId + KillCount),
// hold (HoldTimeS while inside). Side effects keyed by row Id: activate_alarm
// emits the 38 m yard alarm; defend_bridge triggers the director defense wave.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "RCObjectiveManager.generated.h"

class ARCObjectiveMarker;
class ARCSpawnDirector;
class UDataTable;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRCObjectiveEvent, FName, ObjectiveId);

USTRUCT(BlueprintType)
struct MYPROJECT_API FRCObjectiveRow : public FTableRowBase
{
	GENERATED_BODY()

	/** Row key: reach_plaza, clear_tomb, vault_ring, activate_alarm, ... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	FName Id = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	FText Hint;

	/** Kill-gate horde (Hordes.csv id); empty = no kill gate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	FName HordeId = NAME_None;

	/** Target in LAYOUT meters (east+, south+); converted like levelgen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	float TargetX_M = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	float TargetZ_M = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	float RadiusM = 10.0f;

	/** Kills to credit inside the radius; 0 = reach-only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	int32 KillCount = 0;

	/** Seconds to hold inside the radius; 0 = no hold gate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	float HoldTimeS = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	FName NextId = NAME_None;
};

UCLASS()
class MYPROJECT_API ARCObjectiveManager : public AActor
{
	GENERATED_BODY()

public:
	ARCObjectiveManager();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Override table (levelgen/S5 sets it when the default path moves). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Objectives")
	TObjectPtr<UDataTable> ObjectiveTable = nullptr;

	UPROPERTY(BlueprintAssignable, Category = "RC|Objectives")
	FOnRCObjectiveEvent OnObjectiveStarted;

	UPROPERTY(BlueprintAssignable, Category = "RC|Objectives")
	FOnRCObjectiveEvent OnObjectiveCompleted;

	UPROPERTY(BlueprintAssignable, Category = "RC|Objectives")
	FOnRCObjectiveEvent OnChainFinished;

	UFUNCTION(BlueprintPure, Category = "RC|Objectives")
	FName GetActiveObjectiveId() const { return ActiveObjectiveId; }

	/** Active row copy (false when the chain is finished/empty). */
	UFUNCTION(BlueprintPure, Category = "RC|Objectives")
	bool GetActiveRow(FRCObjectiveRow& OutRow) const;

	/** 0-1 progress for kill/hold gates (reach rows report arrival proximity). */
	UFUNCTION(BlueprintPure, Category = "RC|Objectives")
	float GetProgress01() const;

	/** Checkpoint restore: restart the chain at Id (false when unknown). */
	UFUNCTION(BlueprintCallable, Category = "RC|Objectives")
	bool JumpToObjective(FName Id);

	/** Layout meters (east X, south Z) -> world cm. Mirrors levelgen exactly. */
	UFUNCTION(BlueprintPure, Category = "RC|Objectives")
	static FVector LayoutMetersToWorld(float X_M, float Z_M);

private:
	UPROPERTY()
	TObjectPtr<ARCObjectiveMarker> Marker = nullptr;

	UPROPERTY()
	TObjectPtr<ARCSpawnDirector> Director = nullptr;

	TArray<FRCObjectiveRow> Chain;
	FName ActiveObjectiveId = NAME_None;
	int32 KillsCredited = 0;
	float HoldAccumS = 0.0f;
	bool bDefenseWaveFired = false;

	void LoadChain();
	void LoadChainFromCSV();
	void StartObjective(const FRCObjectiveRow& Row);
	void CompleteActive();
	const FRCObjectiveRow* FindRow(FName Id) const;
	void EnsureDirectorBound();

	UFUNCTION()
	void HandleZombieDied(AActor* Zombie, FName HordeId, FVector DeathLocation);
};
