// Ruined City -- Stage 1 feel.
// Footstep timing events: distance-timed step + landing events exposing speed, airborne,
// crouch and sprint state. S4 binds OnFootstep/OnLanded for audio; S1 noise hooks read
// GetLastStepInfo() to emit gait-appropriate noise via URCNoiseSubsystem (stealth agent).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RCFootstepComponent.generated.h"

USTRUCT(BlueprintType)
struct FRCFootstepInfo
{
	GENERATED_BODY()

	// Horizontal speed in cm/s at the moment of the step.
	UPROPERTY(BlueprintReadOnly, Category = "RC|Footsteps")
	float Speed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RC|Footsteps")
	bool bAirborne = false;

	UPROPERTY(BlueprintReadOnly, Category = "RC|Footsteps")
	bool bCrouched = false;

	UPROPERTY(BlueprintReadOnly, Category = "RC|Footsteps")
	bool bSprinting = false;

	UPROPERTY(BlueprintReadOnly, Category = "RC|Footsteps")
	FVector Location = FVector::ZeroVector;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRCFootstepSignature, const FRCFootstepInfo&, Info);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRCLandedSignature, float, FallSpeed);

UCLASS(ClassGroup = (RC), meta = (BlueprintSpawnableComponent))
class MYPROJECT_API URCFootstepComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URCFootstepComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Fired every StepDistance* cm of grounded travel above MinStepSpeed.
	UPROPERTY(BlueprintAssignable, Category = "RC|Footsteps")
	FRCFootstepSignature OnFootstep;

	// Fired on airborne->grounded transitions. FallSpeed is cm/s of descent at touchdown.
	UPROPERTY(BlueprintAssignable, Category = "RC|Footsteps")
	FRCLandedSignature OnLanded;

	// RCPlayerCharacter sets this from its sprint state; the speed threshold is a fallback.
	UFUNCTION(BlueprintCallable, Category = "RC|Footsteps")
	void SetSprinting(bool bNewSprinting) { bSprintingFlag = bNewSprinting; }

	UFUNCTION(BlueprintPure, Category = "RC|Footsteps")
	FRCFootstepInfo GetLastStepInfo() const { return LastStepInfo; }

protected:
	// Distances retune against URCBalanceData speeds (walk 420 / sprint 580 / crouch 200 cm/s).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Footsteps", meta = (ClampMin = "1.0"))
	float StepDistanceWalk = 190.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Footsteps", meta = (ClampMin = "1.0"))
	float StepDistanceSprint = 230.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Footsteps", meta = (ClampMin = "1.0"))
	float StepDistanceCrouch = 130.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Footsteps", meta = (ClampMin = "0.0"))
	float MinStepSpeed = 50.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Footsteps", meta = (ClampMin = "0.0"))
	float SprintSpeedThreshold = 500.0f;

private:
	float DistanceSinceStep = 0.0f;
	FVector LastLocation = FVector::ZeroVector;
	bool bWasAirborne = false;
	float LastVerticalSpeed = 0.0f;
	bool bSprintingFlag = false;
	FRCFootstepInfo LastStepInfo;
};
