// Ruined City -- Stage 1 feel.
// Frozen interface: stages/stage-1.md ("Feel" row) -- trauma shake + sprint FOV +6 (toggleable).
// Base must be APlayerCameraManager, hence the A-prefix (not URCCameraManager).
// Web-verified: UpdateViewTarget(FTViewTarget&, float) is the override point subclasses use
// to post-adjust OutVT.POV after Super (UE 5.8/5.9 camera-stack references).
#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "RCCameraManager.generated.h"

UCLASS(Blueprintable, BlueprintType, Category = "RC|Camera")
class MYPROJECT_API ARCCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	ARCCameraManager();

	// Applies trauma decay, punch recovery, sprint-FOV easing, then procedural shake onto the POV.
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

	// Adds trauma in 0..1 (clamped). Trauma decays at TraumaDecayPerSecond; shake scales with Trauma^2.
	UFUNCTION(BlueprintCallable, Category = "RC|Camera")
	void AddTrauma(float Amount);

	// Kicks the view upward by StrengthDegrees; recovers to zero at PunchRecoveryPerSecond.
	UFUNCTION(BlueprintCallable, Category = "RC|Camera")
	void AddPunch(float StrengthDegrees);

	// Driven by RCPlayerCharacter locomotion each tick (sprint state for the FOV kick).
	UFUNCTION(BlueprintCallable, Category = "RC|Camera")
	void SetSprinting(bool bNewSprinting);

	UFUNCTION(BlueprintPure, Category = "RC|Camera")
	float GetTrauma() const { return Trauma; }

	UFUNCTION(BlueprintPure, Category = "RC|Camera")
	bool IsSprinting() const { return bSprinting; }

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Trauma", meta = (ClampMin = "0.0"))
	float TraumaDecayPerSecond = 1.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Trauma", meta = (ClampMin = "0.0"))
	float MaxRotationShakeDegrees = 3.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Trauma", meta = (ClampMin = "0.0"))
	float MaxRollShakeDegrees = 2.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Trauma", meta = (ClampMin = "0.0"))
	float MaxLocationShakeCM = 12.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Trauma", meta = (ClampMin = "0.1"))
	float ShakeFrequency = 34.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Punch", meta = (ClampMin = "0.1"))
	float PunchRecoveryPerSecond = 10.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Punch", meta = (ClampMin = "0.0"))
	float MaxPunchDegrees = 25.0f;

	// Frozen toggle: sprint widens FOV by SprintFOVBoost (+6 per stage-1) when true.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Camera|Sprint")
	bool bSprintFOVEnabled = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Sprint")
	float SprintFOVBoost = 6.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Camera|Sprint", meta = (ClampMin = "0.1"))
	float SprintFOVInterpSpeed = 6.0f;

private:
	UPROPERTY(Transient)
	float Trauma = 0.0f;

	UPROPERTY(Transient)
	float PunchPitchOffset = 0.0f;

	UPROPERTY(Transient)
	float CurrentFOVOffset = 0.0f;

	UPROPERTY(Transient)
	float ShakeTime = 0.0f;

	bool bSprinting = false;

	void ApplyProceduralShake(FMinimalViewInfo& POV) const;
};
