// Ruined City Level 1 -- S1 player: first-person survivor character.
// PRD section Starting numbers: walk 4.2 / sprint 5.8 / crouch 2.0 m/s, HP 100,
// stamina sprint model, noise crouch 3 / walk 10 / sprint 28 m.
// Stage-1: stamina EXHAUSTED 15 s slow, crouch toggle(C)+hold(Ctrl), jump,
// HP/damage/death->death-school payload, interact trace + E, movement-noise
// hooks, HIDDEN query via ARCCoverZone, FP camera + arms anchor for S5.
// Single-player (PRD n/a multiplayer): no replication.

#pragma once

#include "CoreMinimal.h"
#include "ShooterCharacter.h"
#include "RCInteractable.h"
#include "URCWeaponComponent.h" // ERCWeaponSlot + weapon component (world shadow)
#include "RCPlayerCharacter.generated.h"

// ---- S1 cross-agent forward declarations (owned by S1-stealth; full headers
//      included in RCPlayerCharacter.cpp at integration) ----
class URCNoiseSubsystem;          // UWorldSubsystem, EmitNoise(FVector,float,float,ERCNoiseSource)
class ARCCoverZone;               // AActor, IsHiddenFor(AActor*)
class URCBalanceData;            // plain struct + CSV loader (URCBalanceData.h)
enum class ERCNoiseSource : uint8; // UENUM in RCNoiseTypes.h {Player,Trap,Alarm,Ambient}

class UCameraComponent;
class USceneComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UPoseableMeshComponent;
class UInputAction;
class UAnimationAsset;
class UAnimInstance;
struct FInputActionValue;

/** Locomotion mode for noise mapping, stamina, and HUD (S5). */
UENUM(BlueprintType)
enum class ERCLocomotion : uint8
{
	Still  UMETA(DisplayName = "Still"),
	Crouch UMETA(DisplayName = "Crouch"),
	Walk   UMETA(DisplayName = "Walk"),
	Sprint UMETA(DisplayName = "Sprint")
};

/** Death payload consumed by S5 Death School / bestiary UI. */
USTRUCT(BlueprintType)
struct MYPROJECT_API FRCDeathPayload
{
	GENERATED_BODY()

	/** Stable cause tag, e.g. "Zombie", "Trap.Sniper", "Trap.Gas", "Fall", "Unknown". */
	UPROPERTY(BlueprintReadOnly, Category = "RC|Death")
	FName CauseTag = NAME_None;

	/** Killer actor if any (may be null for zone/fall deaths). */
	UPROPERTY(BlueprintReadOnly, Category = "RC|Death")
	TObjectPtr<AActor> Killer = nullptr;

	/** World location of death (cm, UE mapping: X=south+, Y=east+ per html-extract). */
	UPROPERTY(BlueprintReadOnly, Category = "RC|Death")
	FVector DeathLocation = FVector::ZeroVector;

	/** World time of death (seconds). */
	UPROPERTY(BlueprintReadOnly, Category = "RC|Death")
	float TimeSeconds = 0.f;

	/** One-line survival hint shown on the death screen. */
	UPROPERTY(BlueprintReadOnly, Category = "RC|Death")
	FText HintText;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerDied, const FRCDeathPayload&, Payload);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHealthChanged, float, NewHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnStaminaChanged, float, NewStamina, bool, bExhaustedNow);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnInteractTargetChanged, AActor*, NewTarget);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnFootstep, FVector, Location, float, NoiseRadiusCm, bool, bCrouched);

/**
 * ARCPlayerCharacter -- first-person survivor.
 * Speeds/noise/HP default to frozen PRD values; ApplyBalanceData() lets the
 * stealth-owned URCBalanceData/CSV override them at integration (S1-SEAM).
 * Feel-owned systems (URCCameraManager trauma/FOV, footstep SFX, runtime input
 * context) observe via IsSprinting()/OnFootstep; this class never touches them.
 */
UCLASS(Config = Game)
class MYPROJECT_API ARCPlayerCharacter : public AShooterCharacter
{
	GENERATED_BODY()

public:
	ARCPlayerCharacter();

	// ---- Components (S5 arms mesh attaches to ArmsAnchor) ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera = nullptr;

	/** Anchor in front of the camera for the S5 first-person arms mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Camera")
	TObjectPtr<USceneComponent> ArmsAnchor = nullptr;

	/** Camera-attached first-person arms/body mesh. Separate from the world body so
	 *  walking/running arm motion stays visible even when the camera pitches. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Camera")
	TObjectPtr<USkeletalMeshComponent> FirstPersonArmsMesh = nullptr;

	/** Laser rifle: 30/mag x5 mags, hitscan beam, melee swing when dry. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	TObjectPtr<URCWeaponComponent> Weapon = nullptr;

	// ---- Enhanced Input actions (assets assigned in editor/BP; null-safe binds) ----
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> MoveAction = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> LookAction = nullptr;
	/** Template mouse-look twin (bound alongside LookAction; only the mapped one fires). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> MouseLookAction = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> SprintAction = nullptr;
	/** C: toggle crouch. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> CrouchToggleAction = nullptr;
	/** Ctrl: hold crouch. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> CrouchHoldAction = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> JumpAction = nullptr;
	/** E: interact/disarm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> InteractAction = nullptr;
	/** LMB: fire rifle / melee swing when out of ammo. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> FireAction = nullptr;
	/** R: reload. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> ReloadAction = nullptr;
	/** RMB: aim down the scope (hold). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> AimAction = nullptr;
	/** F: toggle the gun-mounted flashlight (runtime action from RCInputBuilder). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> FlashlightAction = nullptr;
	/** 1: rifle slot; 2: knife slot; 3: grenade slot; Q: quick-swap rifle <-> knife. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> SelectRifleAction = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> SelectKnifeAction = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> SelectGrenadeAction = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Input")
	TObjectPtr<UInputAction> QuickSwapWeaponAction = nullptr;

	// ---- Tuning: frozen PRD/URCBalanceData values (m/s, m, HP) ----
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning", meta = (ClampMin = "0.1"))
	float WalkSpeedMps = 4.2f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning", meta = (ClampMin = "0.1"))
	float SprintSpeedMps = 5.8f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning", meta = (ClampMin = "0.1"))
	float CrouchSpeedMps = 2.0f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning", meta = (ClampMin = "1.0"))
	float MaxHealth = 100.f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning", meta = (ClampMin = "1.0"))
	float MaxStamina = 100.f;
	/** Stamina drain while sprinting+moving (~12 s of sprint: crosses C3 plaza once). */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning")
	float StaminaDrainRate = 9.f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning")
	float StaminaRegenRate = 22.f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning")
	float StaminaRegenDelay = 1.f;
	/** EXHAUSTED slow duration (stage-1 frozen: 15 s, sprint blocked, walk x0.6). */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning")
	float ExhaustDuration = 15.f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float ExhaustSlowMultiplier = 0.6f;
	/** E-interact reach in meters (sphere sweep from camera). */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning")
	float InteractRangeM = 4.8f;
	// Noise radii in meters (PRD/html-extract; emitted to subsystem in meters -- frozen units).
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise")
	float NoiseCrouchM = 3.f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise")
	float NoiseWalkM = 10.f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise")
	float NoiseSprintM = 28.f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NoiseIntensityCrouch = 0.25f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NoiseIntensityWalk = 0.5f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NoiseIntensitySprint = 1.f;
	/** Meters travelled per footstep noise event, per gait. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise")
	float StrideCrouchM = 1.6f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise")
	float StrideWalkM = 2.4f;
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "RC|Tuning|Noise")
	float StrideSprintM = 3.f;

	// ---- Live state ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|State")
	float Health = 100.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|State")
	float Stamina = 100.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|State")
	bool bExhausted = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|State")
	bool bDead = false;
	// AI-clone visual: socketed rifle + forced hold pose (not local player).
	bool bCloneVisual = false;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> CloneIdleAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> CloneJogAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> CurrentCloneAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloneRifle = nullptr;
	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> ClonePoseMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|State")
	bool bSprinting = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|State")
	TObjectPtr<AActor> CurrentInteractTarget = nullptr;

	// ---- Events for HUD/audio/death-school (S4/S5 subscribers) ----
	UPROPERTY(BlueprintAssignable, Category = "RC|Events")
	FOnPlayerDied OnPlayerDied;
	UPROPERTY(BlueprintAssignable, Category = "RC|Events")
	FOnHealthChanged OnHealthChanged;
	UPROPERTY(BlueprintAssignable, Category = "RC|Events")
	FOnStaminaChanged OnStaminaChanged;
	UPROPERTY(BlueprintAssignable, Category = "RC|Events")
	FOnInteractTargetChanged OnInteractTargetChanged;
	UPROPERTY(BlueprintAssignable, Category = "RC|Events")
	FOnFootstep OnFootstep;

	// ---- AActor/ACharacter ----
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Override PRD defaults from the stealth-owned URCBalanceData (CSV-loaded). Null-safe. */
	void ApplyBalanceData(const URCBalanceData* Data);

	// ---- Queries (HUD/AI/feel) ----
	/** HIDDEN iff inside an ARCCoverZone that reports IsHiddenFor(this) (stage-1). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Stealth")
	bool IsHiddenFromAI() const;

	/** LOUD chip: sprinting in the open, or a loud noise emitted <1 s ago. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Stealth")
	bool IsLoud() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|State")
	ERCLocomotion GetLocomotion() const;
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|State")
	bool IsSprinting() const { return bSprinting; }
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|State")
	bool IsExhausted() const { return bExhausted; }
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|State")
	bool IsDead() const { return bDead; }
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|State")
	float GetHealthPercent() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|State")
	float GetStaminaPercent() const { return MaxStamina > 0.f ? Stamina / MaxStamina : 0.f; }
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|State")
	FRCDeathPayload GetDeathPayload() const { return DeathPayload; }

	/** Current [E] prompt text (empty when no target). S5 HUD polls this. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Interact")
	FText GetInteractPrompt() const;

	/** Fire OnInteract on the current target (also bound to E). */
	UFUNCTION(BlueprintCallable, Category = "RC|Interact")
	void TryInteract();

	/** Heal up to MaxHealth (medkits: +50 per PRD; no overheal). */
	UFUNCTION(BlueprintCallable, Category = "RC|State")
	void Heal(float Amount);

	/** Checkpoint respawn (S3): teleport, full vitals, clear dead/exhaust/crouch. */
	UFUNCTION(BlueprintCallable, Category = "RC|State")
	void RespawnAtCheckpoint(FVector Location, FRotator Rotation);

	// ---- Player world shadow (Epic first-person rendering: ONE coherent
	//      world-space body casts the shadow and shows in the mirror) ----
	/** Create the held-item meshes for the world body's right hand (player
	 *  only): knife / grenade static meshes, WorldSpaceRepresentation so they
	 *  cast the owner's shadow. */
	void SetupWorldShadowItems();
	/** Apply the active weapon slot to the world body: which item is visible
	 *  (rifle / knife / grenade), its WorldSpaceRepresentation flags, the body
	 *  anim blueprint (ABP_TP_Rifle for rifle, ABP_Unarmed otherwise) and the
	 *  `WorldShadow:` diagnostic line. */
	void ApplyWorldShadowSlot(ERCWeaponSlot Slot, const TCHAR* Reason);
	/** Play a one-shot clip on the world body (reload / knife swing / grenade
	 *  throw); the slot's locomotion blueprint is restored afterwards. */
	void PlayWorldBodyAction(UAnimationAsset* Clip, float PlayRate);

protected:
	// ---- Input handlers (Enhanced Input; see SetupPlayerInputComponent) ----
	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandleSprintStarted(const FInputActionValue& Value);
	void HandleSprintCompleted(const FInputActionValue& Value);
	void HandleCrouchToggle(const FInputActionValue& Value);
	void HandleCrouchHoldStarted(const FInputActionValue& Value);
	void HandleCrouchHoldCompleted(const FInputActionValue& Value);
	void HandleJumpStarted(const FInputActionValue& Value);
	void HandleJumpCompleted(const FInputActionValue& Value);
	void HandleInteractStarted(const FInputActionValue& Value);
	void HandleFire(const FInputActionValue& Value);
	void HandleFireStarted(const FInputActionValue& Value);
	void HandleFireCompleted(const FInputActionValue& Value);
	void HandleReload(const FInputActionValue& Value);
	void HandleAimStarted(const FInputActionValue& Value);
	void HandleFlashlightToggle(const FInputActionValue& Value);
	void HandleSelectRifle(const FInputActionValue& Value);
	void HandleSelectKnife(const FInputActionValue& Value);
	void HandleSelectGrenade(const FInputActionValue& Value);
	void HandleQuickSwapWeapon(const FInputActionValue& Value);

	/** Bound to ACharacter::LandedDelegate in BeginPlay (landing noise hook). */
	UFUNCTION()
	void HandleLanded(const FHitResult& Hit);

	/** Per-tick: consume weapon-component body-action cues and hand the pose
	 *  back to the slot's anim blueprint when a body clip ends. */
	void UpdateWorldShadow();

	/** Crouch()/UnCrouch() from toggle+hold state. */
	void ApplyCrouchState();
	/** Push Walk/Sprint/Crouch/EXHAUSTED speeds into CharacterMovement (m->cm). */
	void UpdateGroundSpeed();
	/** Sprint/stamina/exhaust integration. */
	void UpdateSprintAndStamina(float DeltaSeconds);
	/** Footstep distance accumulator -> movement-noise hook. */
	void UpdateFootsteps(float DeltaSeconds);
	/** Camera sphere sweep for the nearest IRCInteractable. */
	void UpdateInteractTarget();
	/** Single movement-noise emission (walk/crouch/sprint/jump/land). */
	void EmitLocomotionNoise(ERCLocomotion Locomotion, float IntensityOverride = -1.f);
	void StartExhausted();
	void Die(AController* EventInstigator, AActor* DamageCauser, const FDamageEvent& DamageEvent);

private:
	bool bWantsSprint = false;
	/** Previous-frame sprint state: edge detection for the sprint-start voice. */
	bool bWasSprinting = false;
	bool bCrouchToggled = false;
	bool bCrouchHeld = false;
	float DistanceSinceStep = 0.f;
	float LastSprintTime = -100.f;
	float ExhaustTimeLeft = 0.f;
	float LastNoiseTime = -100.f;
	bool bLastNoiseLoud = false;
	FRCDeathPayload DeathPayload;

	/** World-body held item meshes (player only, WorldSpaceRepresentation). */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> WorldShadowKnife = nullptr;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> WorldShadowGrenade = nullptr;
	/** Body anim blueprints: rifle locomotion vs unarmed (knife / grenade). */
	UPROPERTY()
	TSubclassOf<UAnimInstance> RifleBodyAnimClass = nullptr;
	UPROPERTY()
	TSubclassOf<UAnimInstance> UnarmedBodyAnimClass = nullptr;
	/** Active body anim blueprint (so the swap only happens on change). */
	UPROPERTY()
	TSubclassOf<UAnimInstance> CurrentBodyAnimClass = nullptr;
	/** True while a body one-shot clip (reload / swing / throw) owns the pose;
	 *  the slot's locomotion blueprint is restored when the clip ends. */
	bool bBodyActionActive = false;
	/** World time at which the current body clip stops owning the pose. */
	double BodyActionUntil = 0.0;
	/** Last weapon-component body-action cue consumed. */
	int32 LastWorldBodyActionSerial = 0;
	/** World-body one-shot clips (unarmed attack for knife/throw, rifle reload). */
	UPROPERTY()
	TObjectPtr<UAnimationAsset> BodyReloadAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> BodyKnifeAttackAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> BodyGrenadeThrowAnim = nullptr;
	/** Slot last applied to the world body (for change detection). */
	ERCWeaponSlot WorldShadowSlot = ERCWeaponSlot::Rifle;
	bool bWorldShadowSlotValid = false;
	/** Viewmodel debug logger: writes camera/hand/body/gun directions to a
	 *  per-launch text file under Saved/RCDebug/ so alignment issues can be
	 *  pinpointed from the numbers. Emits one line every ~0.5 s. */
	void EmitDebugSnapshot();
	FString DebugLogPath;
	float DebugLogTimer = 0.f;
};
