// Ruined City -- checkpoint trigger volume (Stage 3, solo-authored).
// Placed by levelgen at breather points (START A4, D2 bunker, ...): on player
// entry it saves the checkpoint at its own transform, optionally heals the
// squad (D2), and debounces re-entry for 5 s. Facing = respawn facing.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCCheckpointTrigger.generated.h"

class UBoxComponent;

UCLASS()
class MYPROJECT_API ARCCheckpointTrigger : public AActor
{
	GENERATED_BODY()

public:
	ARCCheckpointTrigger();

	/** Checkpoint id written to the slot (must be unique per trigger). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Save")
	FName CheckpointName = NAME_None;

	/** D2 bunker behavior: full-heal every living companion on entry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Save")
	bool bHealSquad = false;

	/** Re-entry debounce (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Save")
	float DebounceS = 5.0f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Save")
	TObjectPtr<UBoxComponent> TriggerBox = nullptr;

	virtual void BeginPlay() override;

private:
	float LastSaveTime = -1000.0f;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
		const FHitResult& SweepResult);
};
