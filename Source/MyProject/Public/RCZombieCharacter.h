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
class USphereComponent;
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

/** Why a spawn candidate was rejected (horde gate diagnostics). */
UENUM(BlueprintType)
enum class ERCSpawnReject : uint8
{
	None	UMETA(DisplayName = "None"),
	/** No walkable floor under the candidate, or the floor is a wall face. */
	Ground	UMETA(DisplayName = "Ground"),
	/** Capsule overlaps blocking WorldStatic geometry (wall / building interior). */
	Overlap	UMETA(DisplayName = "Overlap")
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

	// ---- Collision shape per kind (single source of truth for spawn checks) ----
	/** Body capsule for a kind. Humanoids: 34/88 (matches the player capsule and
	 *  the scaled mannequin torso). Wolf: 34/55 -- low shoulder-height profile
	 *  sized to cover the horizontal quadruped's BODY CORE; the head is covered
	 *  by HeadBlocker instead (a vertical capsule cannot cover a long snout).
	 *  Radius 34 keeps the 68 cm diameter well inside the 1.5-2 m city doorways. */
	static void GetKindCapsuleSize(EZombieKind Kind, float& OutRadiusCm, float& OutHalfHeightCm);

	/**
	 * Shared spawn validator: the ONE place every zombie spawn path goes through
	 * (URCZombieSpawner scatter/home spawns, ARCSpawnDirector defense waves).
	 *
	 * Returns true when OutValidatedLocation is a safe spawn point for Kind, with
	 * (a) the candidate accepted by the navmesh -- ProjectPointToNavigation
	 *     returns the CLOSEST navmesh point even for far-off input, so the raw
	 *     point is rejected and the projected point is used ONLY when the
	 *     projection moved it a small, sane distance (a large delta means the raw
	 *     point was off-nav / inside geometry);
	 * (b) no blocking overlap of WorldStatic geometry against the kind's own
	 *     capsule at the final location.
	 * On failure the helper nudges through a small ring of nearby candidates; if
	 * none is valid it returns false and the caller must skip the spawn (the
	 * helper logs the skip once per caller-supplied log key).
	 */
	static bool ValidateSpawnLocation(UWorld* World, const FVector& CandidateUE, EZombieKind Kind,
		FVector& OutValidatedLocation, const FString& LogKey = FString(),
		ERCSpawnReject* OutReject = nullptr);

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

	/** Death impulse scale (point-hit aware): scales the physics impulse for
	 *  the wolf ragdoll and picks the direction a humanoid corpse collapses. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Death")
	float DeathImpulseScale = 1.0f;

	/** Corpse collapse duration (s): the body tips over and the limbs settle in
	 *  this window, then the pose is frozen and the actor stops ticking. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Death",
		meta = (ClampMin = "0.05"))
	float CorpseCollapseTime = 0.55f;

	// ---- Explosive blast: gibbing + blast-flavoured death ----
	/**
	 * Called by ARCGrenadeProjectile::Explode() immediately BEFORE it applies
	 * the blast damage to this zombie, so Die() can see the blast that killed
	 * it. bGibEligible means the zombie was inside the blast's inner radius and
	 * must be blown into chunks instead of collapsing (only when the blast is
	 * actually lethal). The blast actor calls ClearBlastIncoming() right after
	 * ApplyDamage, so a survivor never carries stale context.
	 */
	void NotifyBlastIncoming(const FVector& BlastCentre, float BlastRadiusCm, bool bGibEligible);
	/** Drop any pending blast context (survivor, or a non-lethal frame). */
	void ClearBlastIncoming();
	/** Endless-horde flag: this zombie is permanently in Chase on the player
	 *  from spawn (brain: no sight/hearing needed, never returns to
	 *  wander/investigate; speed: chase speed applied every tick and nothing
	 *  may lower it). Set by the spawner on every horde/thrown zombie. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	bool bAlwaysChase = false;

	/** True when this zombie is a horde member (see bAlwaysChase). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	bool IsAlwaysChase() const { return bAlwaysChase; }

	/**
	 * Stealth-then-alarm contract: a horde member only rushes the player once
	 * the GLOBAL horde alarm is up (URCZombieSpawner::RaiseHordeAlarm, raised by
	 * the first zombie that genuinely sees the player). Fails open (true) when
	 * there is no spawner in the world, so an isolated/editor zombie keeps the
	 * old always-chase behaviour.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie")
	bool IsHordeAlarmRaised() const;

	/** True once this zombie was gibbed (body consumed, chunks spawned). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Zombie|Gib")
	bool IsGibbed() const { return bGibbed; }

	// ---- Gib tuning (blast chunk burst; all numbers tunable) ----
	/** Chunks spawned when an inner-blast kill gibs this zombie. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "1", ClampMax = "20"))
	int32 GibChunkCountMin = 5;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "1", ClampMax = "20"))
	int32 GibChunkCountMax = 8;
	/** Outward chunk speed at the blast centre / at the inner-radius rim (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib")
	float GibSpeedMinCmS = 480.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib")
	float GibSpeedMaxCmS = 1300.0f;
	/** Upward kick folded into every chunk launch (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib")
	float GibUpKickMinCmS = 220.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib")
	float GibUpKickMaxCmS = 620.0f;
	/** Seconds before a chunk starts its final sink-and-vanish. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "1.0"))
	float GibDespawnSeconds = 16.0f;
	/** Sink duration at the end of a chunk's life (s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "0.1"))
	float GibSinkSeconds = 3.0f;
	/** Chunk bounciness on world geometry (0 = dead stop, 1 = no energy loss). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GibRestitution = 0.34f;
	/** World bounces before a chunk settles on the ground. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "0", ClampMax = "8"))
	int32 GibMaxBounces = 2;
	/** Fraction of chunks that are bone-white instead of dark red flesh. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GibBoneChunkFraction = 0.22f;
	/** Random scatter radius of chunk spawn points around the corpse centre (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "0.0"))
	float GibScatterRadiusCm = 16.0f;
	/** Outer-blast corpses: how far the collapsed body is shoved away (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib")
	float BlastCorpseShoveCmS = 900.0f;
	/** Outer-blast corpses: shove duration (s); the slide decays to a stop. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Gib",
		meta = (ClampMin = "0.01"))
	float BlastCorpseShoveSeconds = 0.22f;

	// ---- Death drop (always drops; the roll only picks WHICH pickup) ----
	/** Chance a kill drops a grenade pickup instead of a magazine pickup.
	 *  0.1 = 90% magazine / 10% grenade. One roll per kill, always exactly one
	 *  drop at the corpse. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Drops",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GrenadeDropChance = 0.1f;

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

	// ---- Wolf head blocker (quadruped wall-clip fix) ----
	/** Forward collision sphere covering the wolf head/snout. A character capsule
	 *  is vertical-only, so the horizontal quadruped's head extends far in front
	 *  of it and clips through walls; this sphere blocks WorldStatic geometry
	 *  there. It ignores pawns (zombies can still melee) and never affects
	 *  navigation. Enabled only for EZombieKind::Wolf, removed on death. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Zombie|Collision")
	TObjectPtr<USphereComponent> HeadBlocker = nullptr;

	/** Head blocker radius (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Collision")
	float WolfHeadBlockerRadiusCm = 28.0f;

	/** Head blocker centre offset from the capsule centre along actor +X (cm).
	 *  Measured ManNeko bind pose: head bone at local Y +33, snout further
	 *  forward; mesh scale 1.25 -> ~40 cm in front of the capsule axis. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Collision")
	float WolfHeadBlockerForwardCm = 40.0f;

	/** Head blocker centre height relative to the capsule centre (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Zombie|Collision")
	float WolfHeadBlockerUpCm = 12.0f;

	/** Enable/disable the head blocker for the current kind (called by SetKind
	 *  and by the death path). */
	void UpdateHeadBlockerForKind();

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
	/** True when this zombie is close enough to the listener for an ambient
	 *  groan to be audible at all (see URCGameAudio::GetZombieAudibleRangeCm).
	 *  Fail-open when there is no listener yet. */
	bool IsWithinAmbientGroanRange() const;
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

	// ---- Explosive blast state (set by ARCGrenadeProjectile::Explode) ----
	/** A lethal-blast context is pending for the damage call in flight. */
	bool bBlastPending = false;
	/** True when the pending blast is strong enough to gib this zombie. */
	bool bBlastGibEligible = false;
	/** Centre of the pending blast (UE world space). */
	FVector PendingBlastCentre = FVector::ZeroVector;
	/** Normalised strength 0..1 of the pending blast at this zombie. */
	float PendingBlastStrength = 0.0f;
	/** True once the corpse was consumed by a gib burst. */
	bool bGibbed = false;
	/** Remaining corpse slide away from the blast (outer-band kills). */
	float BlastShoveLeft = 0.0f;
	/** Unit direction of that shove (UE world space, horizontal). */
	FVector BlastShoveDir = FVector::ZeroVector;

	/** Blow the body apart: spawn the chunk burst (logged once per victim). */
	void SpawnGibChunks(const FVector& BlastCentre, float BlastStrength);
	/** Hide every body visual so a gibbed zombie leaves no intact corpse. */
	void HideBodyForGib();
	/** Slide a blast-killed corpse away from the explosion (Tick-driven). */
	void UpdateCorpseBlastShove(float DeltaSeconds);

	// ---- Corpse collapse (humanoid death, procedural: no death clips exist) ----
	/** True once the collapse has finished and the pose is frozen forever. */
	bool bCorpseSettled = false;
	/** Collapse direction in actor space (the body tips this way): -1/+1 = the
	 *  side the killing blow pushed the body toward, 0 = pure backward fall. */
	float CorpseFallSide = 0.0f;
	/** True when the body falls FORWARD (face down) instead of backward. */
	bool bCorpseFallsForward = false;
	/** Applies the settled/animating corpse pose to one poseable visual. */
	void ApplyCorpsePose(UPoseableMeshComponent* Visual, const FVector& ComponentForward,
		const FVector& ComponentUp, const FVector& LeftSide, float Alpha);
	/** Stops the actor ticking once the corpse pose is final (cheap corpses). */
	void SettleCorpse();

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
