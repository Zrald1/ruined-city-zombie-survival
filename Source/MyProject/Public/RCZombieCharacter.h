// Ruined City Level 1 -- S2 zombie core: ARCZombieCharacter.
// Cites: stages/stage-2.md (frozen: HP 50 base, kinds 42/50/65, melee <1.8 m,
// 25 dmg, 1.2 s cd, speeds from URCBalanceData, death ragdoll + persist option
// + kill credit, greybox mannequin mesh with 1-var swap), stages/stage-1.md
// (frozen: design values in METERS, ERCNoiseSource enum, cover sight 18 m open
// vs 5.5 m hidden), PRD.md (wander 1.1 / investigate 2.2 / chase 3.1 m/s,
// attack <1.8 m 25 dmg 1.2 s cd, return 8 s), research/html-extract.md
// (UE mapping X = south+, Y = east+; traps deal 999 via TakeDamage, no special
// case here). Single-player (PRD n/a multiplayer): no replication.
// UE 5.9 API only; engine calls web-verified (see S2 notes).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RCZombieCharacter.generated.h"

class AActor;
class AController;
class UAnimInstance;
class UAnimationAsset;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class ARCZombieCharacter;
class URCAntiStuckComponent;
class URCBalanceData;

/** Zombie roster kind. HP only differs per kind (42/50/65); all speeds, attack
 *  range/damage/cooldown come from URCBalanceData::Get so CSV retunes apply. */
UENUM(BlueprintType)
enum class EZombieKind : uint8
{
	/** Fast frail skirmisher: 42 HP. */
	Runner	UMETA(DisplayName = "Runner"),
	/** Base slow-walker horde: 50 HP (stage-2 frozen base). */
	Walker	UMETA(DisplayName = "Walker"),
	/** Heavy bruiser: 65 HP. */
	Brute	UMETA(DisplayName = "Brute"),
	/** Quadruped hunter: frail but outruns sprint (WolfChaseSpeed). */
	Wolf	UMETA(DisplayName = "Wolf")
};

/** Gait selector for ApplyLocomotionSpeed (called by the S2 brain FSM). */
UENUM(BlueprintType)
enum class ERCZombieGait : uint8
{
	Wander		UMETA(DisplayName = "Wander"),
	Investigate	UMETA(DisplayName = "Investigate"),
	Chase		UMETA(DisplayName = "Chase")
};

/** S4 audio hook: which zombie sound the audio system should play. */
UENUM(BlueprintType)
enum class EZombieSoundKind : uint8
{
	Groan	UMETA(DisplayName = "Groan"),
	Attack	UMETA(DisplayName = "Attack"),
	Hit	UMETA(DisplayName = "Hit"),
	Death	UMETA(DisplayName = "Death")
};

/** Kill credit: spawner alive-count, HUD feed, end-screen tally listen here. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnZombieDied,
	ARCZombieCharacter*, Zombie, AController*, Killer, AActor*, DamageCauser);
/** Health bar / damage feedback. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnZombieHealthChanged,
	float, NewHealth, float, MaxHealth);
/** C++-side hit-react listeners (anim plays via PlayHitReact hook for S5). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnZombieHitReact,
	FVector, HitDirection);
/** Fired when a melee swing starts (telegraph for VFX/camera). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnZombieAttackStarted,
	AActor*, Target);
/** Fired at the strike moment; bHit false when the victim left range. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnZombieMeleeStrike,
	AActor*, Target, bool, bHit);
/** S4 audio delegate hook: groan / attack / hit / death requests. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnZombieSound,
	EZombieSoundKind, SoundKind);

/**
 * ARCZombieCharacter -- slow-walker horde zombie.
 * The S2 brain (ARCZombieAIController + URCZombieBrain, separate owner) drives
 * this pawn: it reads senses, steers, picks targets, and calls
 * ApplyLocomotionSpeed / TryStartAttack / RequestGroan. This class owns body,
 * HP, melee timing, damage intake, ragdoll death, corpse policy, greybox
 * visual + tint, and audio delegate hooks. It never touches perception,
 * blackboard, spawner counts, traps, or HUD directly.
 */
UCLASS(Blueprintable)
class MYPROJECT_API ARCZombieCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ARCZombieCharacter();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Damage intake: traps (999), pistol, melee all arrive here. S4 traps need
	 *  no special case. Non-lethal hits play the S5 hit-react hook. */
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

	// ---- Kind / health (frozen HP: base 50, kinds 42/50/65) ----
	/** Roster kind; SetKind applies the matching HP pool. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	EZombieKind ZombieKind = EZombieKind::Walker;

	/** Current HP (float: damage arrives as float). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Zombie")
	float Health = 50.0f;

	/** Max HP for the current kind. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Zombie")
	float MaxHealth = 50.0f;

	/** Frozen HP pool per kind: Runner 42, Walker 50, Brute 65. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	static float GetKindMaxHealth(EZombieKind Kind);

	/** Switch kind and refill HP (safe before or after spawn). */
	UFUNCTION(BlueprintCallable, Category = "RC|Zombie")
	void SetKind(EZombieKind NewKind);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	float GetHealthPercent() const { return MaxHealth > 0.0f ? Health / MaxHealth : 0.0f; }

	// ---- Balance-driven tuning (all read live from URCBalanceData::Get) ----
	/** Push the balance speed for Gait into CharacterMovement (m -> cm). */
	UFUNCTION(BlueprintCallable, Category = "RC|Zombie")
	void ApplyLocomotionSpeed(ERCZombieGait Gait);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	float GetWanderSpeedMps() const;
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	float GetInvestigateSpeedMps() const;
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	float GetChaseSpeedMps() const;
	/** Melee reach in meters (frozen 1.8). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	float GetAttackRangeM() const;
	/** Melee damage (frozen 25). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	float GetAttackDamage() const;
	/** Strike-to-strike cooldown in seconds (frozen 1.2). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	float GetAttackCooldown() const;

	// ---- Melee attack: windup -> strike -> recover, cooldown-gated ----
	/** Swing telegraph before the strike lands (s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Attack")
	float AttackWindupTime = 0.35f;
	/** Recovery after the strike before the body can act (s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Attack")
	float AttackRecoverTime = 0.85f;
	/** Extra reach forgiveness at the strike moment (m); covers frame-step. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Attack")
	float StrikeForgivenessM = 0.4f;

	/** True when alive, idle, cooled down, and Target is within reach. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie|Attack")
	bool CanAttack(const AActor* Target) const;

	/** Start a windup -> strike -> recover cycle vs Target. Returns false when
	 *  CanAttack fails. The strike re-checks range, so dodging out avoids it. */
	UFUNCTION(BlueprintCallable, Category = "RC|Zombie|Attack")
	bool TryStartAttack(AActor* Target);

	/** Cancel a pending windup/strike (brain calls this on target loss/death). */
	UFUNCTION(BlueprintCallable, Category = "RC|Zombie|Attack")
	void StopAttack();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie|Attack")
	bool IsAttacking() const { return bIsAttacking; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie|Attack")
	bool IsAttackOnCooldown() const;

	/** Surface-to-surface horizontal distance to Target in meters (capsule
	 *  radii subtracted, so 1.8 m reach reads from the body's edge). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie|Attack")
	float GetSurfaceDistanceToM(const AActor* Target) const;

	// ---- Death / corpse ----
	/** When true the ragdolled corpse persists; when false it is cleaned up
	 *  after CorpseLifeSpan seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie|Death")
	bool bPersistCorpse = true;

	/** Corpse lifetime in seconds when bPersistCorpse is false. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie|Death",
		meta = (ClampMin = "1.0", EditCondition = "!bPersistCorpse"))
	float CorpseLifeSpan = 20.0f;

	/** Death impulse scale applied to the ragdoll (point-hit aware). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Death")
	float DeathImpulseScale = 1.0f;

	// ---- Greybox visual (mesh swap = this ONE var) ----
	/** THE swap var: greybox mannequin now; set to the licensed zombie mesh on
	 *  import (user-side per sourcing plan). Same skeleton family keeps S5
	 *  anims working. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Visual")
	TObjectPtr<USkeletalMesh> ZombieMesh = nullptr;

	/** S5 anim blueprint class applied to the mesh at BeginPlay (optional). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Visual")
	TSubclassOf<UAnimInstance> ZombieAnimClass;

	/** District-dust corpse tint applied via a dynamic material instance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie|Visual")
	FLinearColor CorpseTint = FLinearColor(0.45f, 0.52f, 0.42f, 1.0f);

	/** Material vector parameter the tint writes; missing params are a no-op. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Visual")
	FName TintParameterName = TEXT("Tint");

	/** Re-apply CorpseTint (call after changing the tint at runtime). */
	UFUNCTION(BlueprintCallable, Category = "RC|Zombie|Visual")
	void ApplyTint();

	/** Swap the body mesh at runtime (updates ZombieMesh + re-applies tint). */
	UFUNCTION(BlueprintCallable, Category = "RC|Zombie|Visual")
	void SetZombieMesh(USkeletalMesh* NewMesh);

	// ---- S5 anim hook ----
	/** Hit-react hook: base C++ is intentionally empty; S5 implements the
	 *  flinch in the anim blueprint. C++ listeners use OnHitReact instead. */
	UFUNCTION(BlueprintNativeEvent, Category = "RC|Zombie|Anim")
	void PlayHitReact(const FVector& HitDirection);

	// ---- Anti-stuck steering (S2 senses-sync; brain feeds it in Chase) ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Zombie")
	TObjectPtr<URCAntiStuckComponent> AntiStuck = nullptr;

	// ---- S4 audio hooks ----
	/** Ambient groans while alive (brain may disable for scripted stealth). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie|Audio")
	bool bAutoGroan = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie|Audio",
		meta = (ClampMin = "0.5", EditCondition = "bAutoGroan"))
	float GroanIntervalMin = 6.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie|Audio",
		meta = (ClampMin = "0.5", EditCondition = "bAutoGroan"))
	float GroanIntervalMax = 14.0f;

	/** Emit one groan request now (no-op while dead). */
	UFUNCTION(BlueprintCallable, Category = "RC|Zombie|Audio")
	void RequestGroan();

	// ---- Events ----
	/** Kill credit for spawner alive-count, HUD feed, end-screen tally. */
	UPROPERTY(BlueprintAssignable, Category = "RC|Zombie|Events")
	FOnZombieDied OnZombieDied;
	UPROPERTY(BlueprintAssignable, Category = "RC|Zombie|Events")
	FOnZombieHealthChanged OnHealthChanged;
	UPROPERTY(BlueprintAssignable, Category = "RC|Zombie|Events")
	FOnZombieHitReact OnHitReact;
	UPROPERTY(BlueprintAssignable, Category = "RC|Zombie|Events")
	FOnZombieAttackStarted OnAttackStarted;
	UPROPERTY(BlueprintAssignable, Category = "RC|Zombie|Events")
	FOnZombieMeleeStrike OnMeleeStrike;
	/** S4 audio: bind groan/attack/hit/death playback here. */
	UPROPERTY(BlueprintAssignable, Category = "RC|Zombie|Events")
	FOnZombieSound OnZombieSound;

protected:
	/** Run ragdoll death: detach brain, stop movement, simulate body, apply
	 *  hit impulse, set corpse policy, broadcast kill credit + death audio. */
	void Die(AController* Killer, AActor* DamageCauser, const FDamageEvent& DamageEvent);

private:
	bool bDead = false;
	bool bIsAttacking = false;
	float LastAttackTime = -1000.0f;

	FTimerHandle AttackWindupHandle;
	FTimerHandle AttackRecoverHandle;
	FTimerHandle GroanHandle;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> TintMID = nullptr;

	/** Audio fan-out: broadcasts OnZombieSound and plays the positional cue
	 *  (imported sample, else the procedural fallback) at this zombie. */
	void EmitZombieSound(EZombieSoundKind SoundKind);
	/** Strike callback (timer-bound, non-UFUNCTION by design). */
	void PerformMeleeStrike(TWeakObjectPtr<AActor> WeakTarget);
	/** Recover callback (timer-bound, non-UFUNCTION by design). */
	void FinishAttack();
	/** One-shot groan callback that reschedules itself (auto-groan chain). */
	void HandleGroanTimer();
	void ScheduleNextGroan();
	void ClearAttackTimers();
	URCBalanceData* GetBalance() const;

	void SetupImportedZombieVisuals();
	void ClearImportedZombieVisuals();
	void UpdateImportedZombieVisual(float DeltaSeconds);
	void StartRetargetedAttackVisuals();
	void StopRetargetedAttackVisuals();
	void StartRetargetedRunVisuals();
	void StopRetargetedRunVisuals();
	void ResetVisualBonesToRest(UPoseableMeshComponent* Visual);
	void ApplyVisualBoneRotation(UPoseableMeshComponent* Visual, FName BoneName,
		float RotX, float RotY = 0.0f, float RotZ = 0.0f);
	void ApplyVisualBoneComponentDelta(UPoseableMeshComponent* Visual, FName BoneName, const FQuat& DeltaComponentQ);
	bool GetVisualBoneChainDirection(UPoseableMeshComponent* Visual, FName BoneName, FName ChildBoneName, FVector& OutDirection) const;
	bool AimVisualBoneChain(UPoseableMeshComponent* Visual, FName BoneName, FName ChildBoneName,
		const FVector& DesiredComponentDirection, float Strength = 1.0f);
	FTransform GetVisualBoneComponentTransform(UPoseableMeshComponent* Visual, int32 BoneIndex) const;
	static FName GetMixamoBoneName(const TCHAR*Suffix);

	UPROPERTY(VisibleAnywhere, Category = "RC|Zombie|Visual")
	TArray<TObjectPtr<UPoseableMeshComponent>> ImportedVisualMeshes;

	UPROPERTY(VisibleAnywhere, Category = "RC|Zombie|Visual")
	TArray<TObjectPtr<USkeletalMeshComponent>> ImportedAttackMeshes;

	UPROPERTY()
	TObjectPtr<UAnimationAsset> RetargetedAttackAnimation = nullptr;

	UPROPERTY()
	TObjectPtr<UAnimationAsset> RetargetedRunAnimation = nullptr;

	UPROPERTY()
	TObjectPtr<UAnimationAsset> RetargetedIdleAnimation = nullptr;

	UPROPERTY()
	TMap<FName, FTransform> VisualRestLocalTransforms;

	bool bImportedVisualsReady = false;
	bool bImportedVisualIsCrawler = false;
	bool bImportedVisualIsWolf = false;
	bool bRetargetedAttackActive = false;
	bool bRetargetedRunActive = false;
	EZombieKind VisualConfiguredKind = EZombieKind::Walker;
	ERCZombieGait CurrentGait = ERCZombieGait::Wander;
	float VisualPhase = 0.0f;
	float VisualGestureSeed = 0.0f;
	int32 VisualGestureSide = 1;
	int32 AttackPatternIndex = 0;
	float DeathVisualTimer = 0.0f;
	FRotator VisualBaseRotation = FRotator::ZeroRotator;
	FVector VisualBaseLocation = FVector::ZeroVector;
	FVector VisualBaseScale = FVector::OneVector;
};
