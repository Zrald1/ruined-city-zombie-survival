// Ruined City -- zombie AI controller (stage 2, stages/stage-2.md).
// AAIController + UAIPerceptionComponent: AISense_Sight (18 m open, 5.5 m covered,
// half-angle from URCBalanceData::ZombieSightHalfAngle = 35 -> 70-degree cone) +
// AISense_Hearing (range covers the loudest balanced noise; per-event cap comes
// from URCNoiseSubsystem::ReportNoiseEvent MaxRange) + AISense_Damage. Cover-aware
// sight runs two layers: live SightRadius refresh via
// ARCCoverZone::GetSightRangeCm (stage-1 frozen) plus a per-target brain gate.
// Hearing runs two layers: perception stimuli + direct URCNoiseSubsystem
// OnNoiseEmitted subscription (catches null-instigator ambient events too).
// Decisions live in URCZombieBrain; this class moves, senses, and hits.
// Sibling contracts: zombie-core sets this as the pawn's AIControllerClass,
// calls UAISense_Damage::ReportDamageEvent in TakeDamage, and binds OnZombieAttack
// for montages; the spawner calls SetHomeLocation (else spawn pos is home).
// ASCII only, UE 5.9 API only.
#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "RCZombieBrain.h"
#include "RCNoiseTypes.h"
#include "Perception/AIPerceptionTypes.h"
#include "RCZombieAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;
class UAISenseConfig_Damage;
class URCBalanceData;
class ARCZombieAIController;
struct FPathFollowingResult;

/** Fired after damage is applied so zombie-core can play montages/VFX. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRCZombieAttack,
	ARCZombieAIController*, Controller, AActor*, Target);
/** Fired on every FSM transition (HUD debug / senses-sync / spawner). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRCZombieStateChanged,
	ARCZombieAIController*, Controller, ERCZombieState, NewState);

UCLASS()
class MYPROJECT_API ARCZombieAIController : public AAIController
{
	GENERATED_BODY()

public:
	ARCZombieAIController();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	// ---- Brain movement API (speeds in m/s, converted to cm/s inside) ----
	bool RequestMoveToLocation(const FVector& Dest, float AcceptanceRadiusCm, float SpeedMs);
	bool RequestMoveToActor(AActor* Goal, float AcceptanceRadiusCm, float SpeedMs);
	void RequestStop();
	bool ApplyMoveSpeed(float SpeedMs);
	void FaceTowards(const FVector& WorldLocation, float DeltaTime, float InterpSpeed);
	void ScanRotate(float DeltaTime, float DegreesPerSecond);

	/** Range-checked melee hit: ApplyDamage(25, 1.2 s cd via brain) + broadcast. */
	bool PerformAttack(AActor* Target);

	// ---- Queries ----
	URCBalanceData* GetBalance() const;
	FVector GetHomeLocation() const { return HomeLocation; }
	void SetHomeLocation(const FVector& Home) { HomeLocation = Home; bHomeOverridden = true; }
	URCZombieBrain* GetBrain() const { return Brain; }
	ERCZombieState GetZombieState() const;
	AActor* GetTargetActor() const;

	/** Prey = possessed pawn NOT driven by a zombie controller (player + squad). */
	bool IsPreyActor(AActor* Actor) const;
	bool IsValidTarget(AActor* Actor) const;

	/** Cover-aware sight range in cm (ARCCoverZone::GetSightRangeCm + balance). */
	float GetSightRangeCmFor(AActor* Target) const;
	/** True when the pawn/target distance is inside the cover-adjusted range. */
	bool PassesCoverSightGate(AActor* Target) const;
	/** Range + half-angle + visibility raycast (independent of stimulus repeats). */
	bool CheckTargetVisible(AActor* Target) const;

	/** True when the controlled pawn is a spawner-owned horde member. */
	bool IsHordeMember() const;
	/** True when the global horde alarm is up (fail-open without a spawner). */
	bool IsHordeAlarmed() const;
	/**
	 * A horde member genuinely saw the player: raise the global alarm (the
	 * spawner plays the wolf howl / horde scream once) and, once it is up,
	 * feed the sighting to the brain so the rush starts immediately.
	 */
	void ReportHordeSighting(AActor* SpottedActor);
	/** Shrink/grow live SightRadius for the focus target (cover-aware sense). */
	void RefreshSightForTarget(AActor* Target);

	// ---- Horde alert (mates inside RadiusM of Location react, one hop) ----
	void BroadcastHordeAlert(const FVector& Location, AActor* AlertInstigator, float RadiusM);
	void ReceiveHordeAlert(const FVector& Location, AActor* AlertInstigator);
	void NotifyBrainStateChanged(ERCZombieState NewState);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Zombie")
	TObjectPtr<UAIPerceptionComponent> Perception;
	UPROPERTY(VisibleAnywhere, Category = "RC|Zombie")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;
	UPROPERTY(VisibleAnywhere, Category = "RC|Zombie")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;
	UPROPERTY(VisibleAnywhere, Category = "RC|Zombie")
	TObjectPtr<UAISenseConfig_Damage> DamageConfig;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Zombie")
	TObjectPtr<URCZombieBrain> Brain;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	FVector HomeLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintAssignable, Category = "RC|Zombie")
	FOnRCZombieAttack OnZombieAttack;
	UPROPERTY(BlueprintAssignable, Category = "RC|Zombie")
	FOnRCZombieStateChanged OnZombieStateChanged;

protected:
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
	UFUNCTION()
	void HandleNoiseEmitted(const FRCNoiseEvent& NoiseEvent);
	UFUNCTION()
	void HandlePawnDamaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
		AController* InstigatedBy, AActor* DamageCauser);

private:
	void SubscribeNoise();
	void UnsubscribeNoise();
	void BindPawnDamage(APawn* InPawn);
	void UnbindPawnDamage();
	void RefreshSensesFromBalance();
	void PollManualSight(float DeltaTime);

	bool bPerceptionBound = false;
	bool bNoiseSubscribed = false;
	bool bDamageBound = false;
	bool bHomeOverridden = false;
	/** Wake-on-spawn sight stimulus is deferred to the first Tick: the spawner
	 *  sets bAlwaysChase AFTER SpawnActor/OnPossess, so the controller cannot
	 *  know at possess time whether it must stay stealthy. */
	bool bWakeStimulusPending = false;
	float SightRefreshLeft = 0.0f;
	float ManualSightPollLeft = 0.0f;
	/** Stealth sight metadata: the candidate the last poll actually saw. */
	TWeakObjectPtr<AActor> LastSighting;
	TWeakObjectPtr<APawn> BoundPawn;
};
