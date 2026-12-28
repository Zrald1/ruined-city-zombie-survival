// Ruined City -- companion follow brain (Stage 3, solo-authored).
// Wedge follow 2.5-5 m, crouch-sync, cover freeze, regroup sprint, anti-strand
// catchup. LOAD-BEARING: while the player is HIDDEN the squad holds crouched
// and never sprints, so companions never pull hordes the player is sneaking.
#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "RCCompanionAIController.generated.h"

class APawn;
class ACharacter;
class ARCCompanionCharacter;

UCLASS()
class MYPROJECT_API ARCompanionAIController : public AAIController
{
	GENERATED_BODY()

public:
	ARCompanionAIController();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaTime) override;

	/** Force an immediate regroup (coach H-events / D2 rally / debug). */
	UFUNCTION(BlueprintCallable, Category = "RC|Squad")
	void RequestRegroup();

	/** Wedge slot offset in cm, player-local (X+ = player forward). */
	UFUNCTION(BlueprintPure, Category = "RC|Squad")
	static FVector GetSlotOffsetCm(int32 Slot);

	/** Acceptance radius for slot arrival (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	float SlotAcceptanceCm = 60.0f;

	/** Beyond this 2D distance (cm) the companion sprints to regroup. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	float RegroupDistCm = 1200.0f;

	/** Beyond this (cm) with no LOS for CatchupTimeS, teleport-catchup fires. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	float CatchupDistCm = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	float CatchupTimeS = 5.0f;

	/** Follow tick interval (s); movement is re-issued on this cadence. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	float FollowTickInterval = 0.15f;

	/** Wedge slot for this follower (spawn director assigns). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	int32 FollowSlot = 0;

private:
	TWeakObjectPtr<APawn> PlayerPawn;
	float FollowTimer = 0.0f;
	float NoLOSTimer = 0.0f;
	bool bRegroupForced = false;

	APawn* ResolvePlayer();
	bool IsPlayerHidden() const;
	bool IsPlayerCrouched() const;
	void UpdateFollow();
	void UpdateCrouchSync(bool bPlayerCrouched, bool bPlayerHidden);
};
