// Ruined City -- anti-stuck steering for zombie chase (Stage 2, senses-sync).
// Frozen masters: stages/stage-2.md (anti-stuck steering on the zombie FSM;
// zombies take S4 trap TakeDamage with no special case -- this component never
// touches damage) and stages/stage-1.md (module MyProject, RC prefix).
//
// What it does: while the brain reports chasing with a desired direction, the
// component watches horizontal speed. Sustained low speed plus a sweep-blocked
// forward path (walls/props on ECC_WorldStatic, other pawns on ECC_Pawn) means
// STUCK. While stuck it emits a sidestep/unstick move vector (poll via
// GetUnstickVector and/or subscribe to OnStuckChanged) and re-tests the side
// until speed recovers, then auto-clears. It never moves the owner itself, so
// it cannot fight the Behavior Tree or CharacterMovement; the brain blends the
// emitted vector into its own move input.
//
// Brain usage (URCZombieBrain Chase tick, every frame):
//   AntiStuck->SetChasing(bIsChasing, DesiredDir);  // DesiredDir horizontal
//   FVector MoveDir = DesiredDir;
//   if (AntiStuck->IsStuck())
//   {
//       MoveDir = AntiStuck->GetUnstickVector();  // normalized, or zero
//   }
//
// Tuning: all thresholds are local UPROPERTYs below. The S1 frozen Balance.csv
// set has no stuck keys, so nothing here reads URCBalanceData; defaults are in
// UE units (cm, cm/s, s, deg) and safe to tune per zombie kind in Blueprints.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RCAntiStuckComponent.generated.h"

/** Broadcast on stuck enter/clear; vector is normalized while stuck, zero when clear. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRCStuckChanged, bool, bStuck, FVector, UnstickVector);

UCLASS(ClassGroup = (RC), meta = (BlueprintSpawnableComponent))
class MYPROJECT_API URCAntiStuckComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URCAntiStuckComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * Brain heartbeat, call every tick. bIsChasing gates detection;
	 * DesiredDirection is the horizontal intent (need not be normalized;
	 * zero vector = no intent = never stuck).
	 */
	UFUNCTION(BlueprintCallable, Category = "RC|AI")
	void SetChasing(bool bIsChasing, FVector DesiredDirection);

	/** True while a stuck condition is active (unstick vector valid). */
	UFUNCTION(BlueprintPure, Category = "RC|AI")
	bool IsStuck() const { return bStuck; }

	/**
	 * Current unstick move vector: horizontal, normalized, length 1 while
	 * stuck; FVector::ZeroVector when not stuck. The brain scales it by its
	 * own chase speed -- this component applies no speed itself.
	 */
	UFUNCTION(BlueprintPure, Category = "RC|AI")
	FVector GetUnstickVector() const;

	/** Silent reset (no broadcast): clears stuck state and all timers. */
	UFUNCTION(BlueprintCallable, Category = "RC|AI")
	void ResetStuckState();

	/** Fired on stuck enter AND auto-recover clear. */
	UPROPERTY(BlueprintAssignable, Category = "RC|AI")
	FOnRCStuckChanged OnStuckChanged;

	/** Horizontal speed below this (cm/s) counts as "not progressing". Default 30 (chase is 310). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "1.0"))
	float StuckSpeedThresholdCmS = 30.0f;

	/** Low-speed seconds before the sweep confirm runs. Default 0.7. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "0.05"))
	float StuckTimeThresholdS = 0.7f;

	/**
	 * Low-speed seconds that force stuck even when the sweep is clear (nav
	 * edges, sliding contacts). Must exceed StuckTimeThresholdS. Default 1.6.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "0.1"))
	float NoProgressTimeS = 1.6f;

	/** Horizontal speed at/above this (cm/s) counts as recovered. Default 60. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "1.0"))
	float RecoverSpeedThresholdCmS = 60.0f;

	/** Sustained recovered-speed seconds before auto-clear. Default 0.4. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "0.05"))
	float RecoverTimeS = 0.4f;

	/** Forward sweep length (cm) for the obstacle confirm. Default 120. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "10.0"))
	float ProbeDistanceCm = 120.0f;

	/** Sweep capsule radius (cm). Default 34 (matches character capsule). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "5.0"))
	float ProbeRadiusCm = 34.0f;

	/** Sweep capsule half-height (cm). Default 88 (matches character capsule). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "10.0"))
	float ProbeHalfHeightCm = 88.0f;

	/** Sidestep candidate angle off the desired dir (deg). Default 70. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "10.0", ClampMax = "150.0"))
	float SidestepAngleDeg = 70.0f;

	/** While stuck, re-pick the side this often (s). Default 0.5. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck", meta = (ClampMin = "0.1"))
	float UnstickRetestTimeS = 0.5f;

	/**
	 * When true (default), low speed must ALSO be sweep-confirmed before the
	 * stuck flag sets (NoProgressTimeS is the backstop). When false, low
	 * speed alone sets stuck after StuckTimeThresholdS.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|AntiStuck")
	bool bRequireObstacleConfirm = true;

private:
	bool bChasing = false;
	FVector DesiredDir = FVector::ZeroVector;
	bool bStuck = false;
	FVector CurrentUnstickDir = FVector::ZeroVector;
	float LowSpeedTimeS = 0.0f;
	float RecoverTimeAccumS = 0.0f;
	float RetestTimerS = 0.0f;
	float SideSign = 1.0f;

	void SetStuck(bool bNewStuck);
	void PickUnstickDir();
	bool IsPathBlocked(const FVector& Dir, float DistanceCm) const;
};
