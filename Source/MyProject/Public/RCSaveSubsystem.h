// Ruined City -- checkpoint save subsystem (Stage 3, solo-authored).
// Owns the RuinedCityCheckpoint slot: triggers save through here, the death
// screen respawns through here. Respawn gathers living companions to the
// player's wedge so a reload never strands the squad across the map.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RCSaveSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRCCheckpointEvent, FName, CheckpointName);

UCLASS()
class MYPROJECT_API URCSaveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Write the checkpoint slot (latest wins). */
	UFUNCTION(BlueprintCallable, Category = "RC|Save")
	void SaveCheckpoint(FName CheckpointName, FVector PlayerLocation, FRotator PlayerRotation);

	/** True when a checkpoint slot exists on disk. */
	UFUNCTION(BlueprintPure, Category = "RC|Save")
	bool HasCheckpoint() const;

	/** Checkpoint name from the slot (NAME_None when empty). */
	UFUNCTION(BlueprintPure, Category = "RC|Save")
	FName GetCheckpointName() const;

	/** Full restore: player vitals+transform, objective jump, squad gather. */
	UFUNCTION(BlueprintCallable, Category = "RC|Save")
	bool RespawnFromCheckpoint();

	UPROPERTY(BlueprintAssignable, Category = "RC|Save")
	FOnRCCheckpointEvent OnCheckpointSaved;

	UPROPERTY(BlueprintAssignable, Category = "RC|Save")
	FOnRCCheckpointEvent OnRespawned;

private:
	static const TCHAR* SlotName() { return TEXT("RuinedCityCheckpoint"); }

	class UCCheckpointSave* LoadSlot() const;
	void GatherLivingSquad(const FVector& PlayerLocation, float PlayerYaw) const;
};
