// Ruined City -- zombie FSM brain (UObject, ticked by ARCZombieAIController).
// Stage 2 (stages/stage-2.md): Wander 1.1 / Investigate 2.2 / Chase 3.1 / Attack /
// Return-after-8s-quiet. Speeds, ranges, damage, cooldowns, timings all come from
// URCBalanceData (stage-1 frozen tuning, PRD numbers). Senses live on the
// controller; this class only decides. Cover rule (stage-1 frozen): overlap +
// crouch = HIDDEN, AI sight 18 m -> 5.5 m via ARCCoverZone::GetSightRangeCm.
// ASCII only, UE 5.9 API only.
#pragma once

#include "CoreMinimal.h"
#include "RCNoiseTypes.h"
#include "RCZombieBrain.generated.h"

class AActor;
class APawn;
class ARCZombieAIController;
class URCBalanceData;

/** Zombie FSM states (stage-2 frozen set). */
UENUM(BlueprintType)
enum class ERCZombieState : uint8
{
	Wander		UMETA(DisplayName = "Wander"),
	Investigate	UMETA(DisplayName = "Investigate"),
	Chase		UMETA(DisplayName = "Chase"),
	Attack		UMETA(DisplayName = "Attack"),
	Return		UMETA(DisplayName = "Return")
};

UCLASS(BlueprintType)
class MYPROJECT_API URCZombieBrain : public UObject
{
	GENERATED_BODY()

public:
	/** Bind to the owning controller; resets the FSM to Wander. */
	void Init(ARCZombieAIController* InOwner);

	/** Advance the FSM; called every tick by the controller. */
	void TickBrain(float DeltaTime);

	// ---- Stimulus inputs (fed by ARCZombieAIController, never called directly) ----
	void NotifySight(AActor* TargetActor, bool bSensed, const FVector& StimulusLocation);
	void NotifyHearing(AActor* Instigator, const FVector& StimulusLocation, float Strength);
	void NotifyNoiseEvent(const FRCNoiseEvent& Event);
	void NotifyDamageSense(AActor* DamagedActor, const FVector& StimulusLocation);
	void NotifyDamaged(AActor* DamageCauser, const FVector& CauserLocation);
	void NotifyHordeAlert(const FVector& Location, AActor* Instigator);
	void NotifyMoveCompleted(bool bSuccess);

	/** Endless-horde mode: permanently chase the player (no sight/hearing
	 *  stimulus, no 8 s quiet return, no drop to wander/investigate). The
	 *  flag is re-read from the pawn (ARCZombieCharacter::IsAlwaysChase) each
	 *  tick so spawn-time ordering never matters. */
	void SetPermanentChase(bool bEnable) { bPermanentChase = bEnable; }
	bool IsPermanentChase() const { return bPermanentChase; }

	// ---- Debug / HUD / spawner queries ----
	ERCZombieState GetState() const { return State; }
	AActor* GetTarget() const { return Target.Get(); }
	float GetQuietDuration() const;
	int32 GetPendingInvestigationCount() const { return InvestigationPoints.Num(); }

	// ---- Tuning that has no balance key (speeds/ranges/timings use URCBalanceData) ----
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float WanderRadiusCm = 420.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float InvestigateAcceptanceCm = 80.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float WanderAcceptanceCm = 150.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float ReturnAcceptanceCm = 120.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float ChaseAcceptanceCm = 120.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	int32 MaxInvestigationPoints = 4;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float MergeRadiusCm = 300.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float ScanDuration = 1.2f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float VisibilityPollInterval = 0.3f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float StuckInterval = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float StuckMinMoveCm = 20.0f;
	/** Attack persists this long after losing sight while the target is in reach. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float AttackLostSightTime = 2.0f;
	/** Farther than this from home counts as displaced (Return-eligible). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float DisplacedRadiusCm = 300.0f;

private:
	// Back-pointer; the controller (our Outer) outlives the brain, so no UPROPERTY.
	ARCZombieAIController* OwnerController = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "RC|ZombieBrain")
	ERCZombieState State = ERCZombieState::Wander;

	TWeakObjectPtr<AActor> Target;
	FVector LastKnownTargetLocation = FVector::ZeroVector;
	float LastStimulusTime = 0.0f;

	TArray<FVector> InvestigationPoints;
	FVector CurrentDest = FVector::ZeroVector;
	bool bHasDestination = false;

	float AttackAvailableTime = 0.0f;
	float ScanTimeLeft = 0.0f;
	float VisibilityPollLeft = 0.0f;
	float StuckTimeLeft = 0.0f;
	FVector StuckAnchor = FVector::ZeroVector;
	int32 StuckCount = 0;
	int32 ReturnRetries = 0;
	float ReturnCooldownLeft = 0.0f;
	float WanderIdleLeft = 0.0f;
	bool bTargetVisibleNow = false;
	bool bDirectMoveFallback = false;
	bool bForceDirectMoveNext = false;

	// ---- Nav-health diagnostics (rate-limited, aggregate) ----
	/** Seconds between per-zombie nav-fallback log lines. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|ZombieBrain")
	float NavFallbackLogInterval = 5.0f;
	/** Per-zombie counter: how many move requests nav has rejected so far. */
	int32 NavRejectCount = 0;
	/** Per-zombie counter: total move requests issued so far. */
	int32 NavRequestCount = 0;
	/** World time of the last per-zombie nav-fallback log line. */
	float LastNavFallbackLogTime = -1000.0f;
	/** True once this zombie has proven "every request so far rejected". */
	bool bLoggedNavBroken = false;

	/** Horde mode: force Target = player + Chase state every tick. */
	void TickPermanentChase(float DeltaTime);
	/** True when the pawn carries ARCZombieCharacter::bAlwaysChase. */
	bool bPermanentChase = false;

	void SetState(ERCZombieState NewState, bool bAlertHorde);
	void EnterWander();
	void EnterInvestigate();
	void EnterChase(bool bAlertHorde);
	void EnterAttack();
	void EnterReturn();

	void UpdateWander(float DeltaTime);
	void UpdateInvestigate(float DeltaTime);
	void UpdateChase(float DeltaTime);
	void UpdateWolfChase(float DeltaTime, class ARCZombieCharacter* Wolf, AActor* Prey);
	void UpdateAttack(float DeltaTime);
	void UpdateReturn(float DeltaTime);
	void UpdateStuck(float DeltaTime);
	void PollTargetVisibility();

	bool IssueMoveToLocation(const FVector& Dest, float AcceptanceCm, float SpeedMs);
	bool IssueMoveToActor(AActor* Goal, float AcceptanceCm, float SpeedMs);
	/** Nav-health diagnostics: rate-limited (once per NavFallbackLogInterval)
	 *  log when a move request fell through to direct movement because nav
	 *  rejected it. Flips to a Warning once every request so far has rejected,
	 *  which is the signal that the navmesh itself is missing/unbuilt. */
	void LogNavFallback(bool bNavAccepted);
	void ClearDestination();
	void UpdateDirectMove(float DeltaTime, float AcceptanceCm);

	void EnqueueInvestigationPoint(const FVector& Point);
	void DropCurrentInvestigationPoint();
	void ArriveInvestigationPoint();
	bool PickWanderPoint(FVector& OutPoint) const;

	void ResetQuiet();
	bool HasValidTarget() const;
	bool IsEngaged() const;
	float GetReturnTime() const;

	URCBalanceData* Balance() const;
	UWorld* BWorld() const;
	APawn* BPawn() const;
};
