// Ruined City -- checkpoint save payload (Stage 3, solo-authored).
// One slot, latest checkpoint wins. Hardcore rule: respawn restores FULL vitals
// (checkpoints are earned breather points), the saved objective, and the dead
// list -- casualties are NEVER resurrected by a reload.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "RCCheckpointSave.generated.h"

UCLASS()
class MYPROJECT_API UCCheckpointSave : public USaveGame
{
	GENERATED_BODY()

public:
	/** Trigger that wrote this checkpoint (e.g. D2 bunker). */
	UPROPERTY(VisibleAnywhere, Category = "RC|Save")
	FName CheckpointName = NAME_None;

	/** Respawn transform (trigger placement, facing the exit). */
	UPROPERTY(VisibleAnywhere, Category = "RC|Save")
	FVector PlayerLocation = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, Category = "RC|Save")
	FRotator PlayerRotation = FRotator::ZeroRotator;

	/** Active objective at save time (chain restarts here). */
	UPROPERTY(VisibleAnywhere, Category = "RC|Save")
	FName ObjectiveId = NAME_None;

	/** Callsigns dead at save time -- reload keeps them dead. */
	UPROPERTY(VisibleAnywhere, Category = "RC|Save")
	TArray<FName> DeadCallsigns;
};
