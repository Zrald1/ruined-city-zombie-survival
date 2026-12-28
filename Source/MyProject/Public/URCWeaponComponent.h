// Ruined City -- laser rifle weapon component: hitscan fire, 30/mag x 5 mags,
// melee swing fallback when bone dry, procedural viewmodel motion.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "URCWeaponComponent.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class USpotLightComponent;
class UMaterialInstanceDynamic;
class UCameraComponent;
class USoundBase;
class UAudioComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UAnimationAsset;
class UAnimMontage;

/** Player weapon: laser rifle with hitscan fire + melee swing when ammo is dry. */
UCLASS(ClassGroup = (RC), meta = (BlueprintSpawnableComponent))
class MYPROJECT_API URCWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URCWeaponComponent();

	// ---- Ammo (frozen: 30 per mag, 5 mags total = 150 shots) ----
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon", meta = (ClampMin = "1"))
	int32 MagazineSize = 30;
	/** Spare magazines carried beyond the loaded one (5 total magazines). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon", meta = (ClampMin = "0"))
	int32 SpareMagazines = 4;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float ReloadTime = 2.2f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float FireInterval = 0.13f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float ShotDamage = 34.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float ShotRangeCm = 8000.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float ShotNoiseRadiusM = 25.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float MeleeDamage = 40.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float MeleeRangeCm = 240.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float MeleeHalfAngleDeg = 60.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float MeleeSwingTime = 0.5f;
	/** Rounds consumed per trigger pull (burst fire matches the burst SFX). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon", meta = (ClampMin = "1"))
	int32 RoundsPerBurst = 3;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float AimFov = 42.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float HipFov = 90.0f;
	/** Damage per individual round inside a burst. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon")
	float BulletDamage = 15.0f;

	// ---- Weapon flashlight tuning ----
	/** Reach in metres (inverse-squared candela light; ~30 m of readable throw). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight", meta = (ClampMin = "1.0"))
	float WeaponLightRangeM = 35.0f;
	/** Full-brightness core of the beam (degrees, half-angle). Tight-ish throw. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight", meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float WeaponLightInnerConeDeg = 8.0f;
	/** Outer penumbra edge (degrees, half-angle). ~18 deg gives a ~16 m pool at 25 m. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight", meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float WeaponLightOuterConeDeg = 18.0f;
	/** Intensity in candela (UE local lights default to Candelas). The night
	 *  cycle's moon is an ARTIFICIAL 120 lux (RCDayNightCycle::NightMoonLux),
	 *  so the old 12000 cd value gave only 13 lux at 30 m - less than a ninth
	 *  of the moon, i.e. invisible. 250000 cd gives ~278 lux at 30 m (~2.3x the
	 *  moon: clearly readable street) and ~1000 lux at 15 m, while staying a
	 *  sane value for a handheld/weapon light in physical terms. Tune here. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight", meta = (ClampMin = "0.0"))
	float WeaponLightIntensityCd = 250000.0f;
	/** Slightly warm-neutral white (~5000 K). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight")
	FLinearColor WeaponLightColor = FLinearColor(1.0f, 0.97f, 0.90f);
	/** Offset from the camera (cm): forward/right/slightly down, roughly at the
	 *  rifle muzzle. Kept under 45 cm so the source can never leave the player
	 *  capsule / dip into the floor when looking straight down (documented UE
	 *  pitfall: a light source inside geometry winks out). It also starts the
	 *  cone ahead of the first-person arms/rifle so the viewmodel is not lit. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight")
	FVector WeaponLightOffset = FVector(40.0f, 8.0f, -6.0f);
	/** Visible weapon-light body mesh (CC0 SM_FlashlightAttachment, real-world
	 *  scale: 10 cm long along +X, 4x6 cm cross-section). Attached under the
	 *  rifle viewmodel; missing asset = warning once, viewmodel unaffected. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight")
	FVector FlashlightMeshOffset = FVector(0.0f, 20.0f, 3.5f);
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight")
	FRotator FlashlightMeshRotation = FRotator(0.0f, 90.0f, 0.0f);
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight", meta = (ClampMin = "0.05"))
	float FlashlightMeshScale = 1.0f;
	/** Day-night progress at/above which the light switches itself ON, and
	 *  at/below which it switches itself OFF (hysteresis band in between keeps
	 *  it from flickering at the boundary; manual F still works inside it). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight")
	float FlashlightAutoOnProgress = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight")
	float FlashlightAutoOffProgress = 0.35f;
	/** Duration of the turn-ON flicker-in (seconds); 0 disables the flicker. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Flashlight", meta = (ClampMin = "0.0"))
	float FlashlightFlickerSeconds = 0.26f;

	// ---- Tracer / muzzle flash tuning ----
	/** Tracer speed in cm/s (350 m/s): fast enough to read as a bullet
	 *  streak, slow enough to perceive travel over 30 m (~85 ms). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Tracer", meta = (ClampMin = "100.0"))
	float TracerSpeedCmPerSec = 35000.0f;
	/** Streak length (cm). Long, thin capsule-like streak, not a dot. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Tracer", meta = (ClampMin = "1.0"))
	float TracerLengthCm = 70.0f;
	/** Streak thickness (cm radius-ish, half-width of the scaled sphere). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Tracer", meta = (ClampMin = "0.1"))
	float TracerWidthCm = 1.5f;
	/** Warm tracer yellow; emissive strength tuned to read day AND night. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Tracer")
	FLinearColor TracerColor = FLinearColor(1.0f, 0.75f, 0.15f);
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Tracer", meta = (ClampMin = "0.0"))
	float TracerEmissiveStrength = 42.0f;
	/** Max life (s) per tracer even if it never arrives (safety despawn). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Tracer", meta = (ClampMin = "0.05"))
	float TracerMaxLife = 0.6f;
	/** Muzzle flash light: warm white-yellow, very brief, high intensity. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|MuzzleFlash", meta = (ClampMin = "0.01"))
	float MuzzleFlashDuration = 0.05f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|MuzzleFlash", meta = (ClampMin = "0.0"))
	float MuzzleFlashIntensity = 22000.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|MuzzleFlash")
	FLinearColor MuzzleFlashColor = FLinearColor(1.0f, 0.86f, 0.55f);
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|MuzzleFlash", meta = (ClampMin = "1.0"))
	float MuzzleFlashRadiusCm = 1200.0f;

	// ---- Live state ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	int32 RoundsInMag = 30;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	int32 ReserveRounds = 120;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	bool bReloading = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	bool bMeleeOnly = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	bool bAiming = false;
	/** 0..1 scope transition; HUD reads it for the reticle fade. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	float AimAlpha = 0.0f;

	/** Fire one shot (LMB). Dry mag -> tries reload; bone dry -> melee swing. */
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void TryFire();
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void TryReload();
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void TryMeleeSwing();
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void SetAiming(bool bNewAim);
	/** Trigger held state: fire audio runs exactly as long as LMB stays down. */
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void SetFireHeld(bool bHeld);

	// ---- Weapon-mounted flashlight (F key) ----
	/** Toggle the gun light (bound to F in ARCPlayerCharacter). */
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void ToggleWeaponLight();
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void SetWeaponLightEnabled(bool bEnabled);
	UFUNCTION(BlueprintPure, Category = "RC|Weapon")
	bool IsWeaponLightEnabled() const { return bWeaponLightOn; }

	/** True while the authored fire clip owns the arms/body pose. */
	bool IsFireAnimActive() const;
	/** Debug access: the FP viewmodel rifle and arms mesh (nullptr if none). */
	UStaticMeshComponent* GetViewmodelRifle() const { return RifleMesh; }
	USkeletalMeshComponent* GetArmsViewmodel() const { return ArmsVM; }
	UPoseableMeshComponent* GetArmsPoseable() const { return ArmsPoseMesh; }
	bool UsesExternalFPSViewmodel() const { return bUseExternalFPSViewmodel; }
	USkeletalMeshComponent* GetExternalArmsViewmodel() const { return ExternalArmsMesh; }
	USkeletalMeshComponent* GetExternalRifleViewmodel() const { return ExternalRifleMesh; }
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Weapon")
	bool IsAiming() const { return bAiming; }
	/** Grant spare rounds (zombie drop pickup); clears melee-only if reloaded. */
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void AddReserveAmmo(int32 Rounds);

	/** Attach the rifle to a hand socket on the FP arms (camera fallback). */
	void SetupViewmodel(UCameraComponent* Camera, USkeletalMeshComponent* ArmsMesh);

	/** Socket the normalized laser rifle onto a body mesh's weapon bone
	 *  (ik_hand_gun, hand_r fallback). Shared by companions and clones. */
	static UStaticMeshComponent* AttachRifleToBody(USkinnedMeshComponent* Body,
		AActor* Outer);

	/** Per-tick clone weapon pose: lays the rifle along the measured
	 *  hand_r -> hand_l axis (grip on the right palm, forestock at the
	 *  left) so the socketed rifle visibly sits in the hands under the
	 *  authored MF_Rifle hold pose. Call every frame after the pose plays. */
	static void PoseRifleOnHands(USkeletalMeshComponent* Body,
		UStaticMeshComponent* Rifle);

	/** Left-hand grip solver shared by squad clones and the FP viewmodel:
	 *  copies Src's pose onto the poseable overlay, then two-bone-IKs
	 *  upperarm_l/lowerarm_l so hand_l lands on GuardW (the handguard
	 *  point), rolls the palm up under the guard, and curls the fingers
	 *  over it. All transforms in world space so scale survives. */
	static void SolveLeftHandGrip(USkeletalMeshComponent* Src,
		class UPoseableMeshComponent* Pose, const FVector& GuardW,
		const FVector& Fwd, const FVector& Up, bool bCopyPose = true);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleMesh = nullptr;
	/** Detachable visual magazine. Child of RifleMesh; animated only during reload. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> MagazineMesh = nullptr;
	/** Round-robin pool of traveling tracer streaks (engine sphere, emissive
	 *  yellow). Purely cosmetic: no collision, no shadows, no gameplay state. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> TracerMeshes;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> TracerMID = nullptr;
	/** Per-tracer flight state (parallel to TracerMeshes). */
	struct FTracerState
	{
		bool bActive = false;
		FVector Start = FVector::ZeroVector;
		FVector Dir = FVector::ForwardVector;
		float Distance = 0.0f;
		float Traveled = 0.0f;
		float Age = 0.0f;
	};
	TArray<FTracerState> Tracers;
	int32 NextTracerIndex = 0;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> MuzzleLight = nullptr;
	/** Gun-mounted flashlight: movable, shadow-casting spot light attached to
	 *  the camera, sitting just ahead of the muzzle so the beam follows the
	 *  aim and never lights the first-person arms/rifle behind it. Off at spawn. */
	UPROPERTY()
	TObjectPtr<USpotLightComponent> WeaponLight = nullptr;
	/** Visible weapon-light body on the rifle viewmodel (no collision). */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FlashlightMesh = nullptr;
	bool bWeaponLightOn = false;
	/** Flicker-in timeline: time left, 0 = idle (no per-frame cost). */
	float WeaponLightFlickerLeft = 0.0f;
	/** Last day-night progress seen; only used to detect transitions. */
	float LastNightProgress = -1.0f;
	/** Cached day-night director (single actor); looked up lazily. */
	UPROPERTY(Transient)
	TWeakObjectPtr<class ARCDayNightCycle> DayNightCycle;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BeamMID = nullptr;
	/** Per-burst one-shot gunshot variants (sfx_shot_1..3). The burst is the
	 *  atomic audible fire event (~7.7/sec sustained), so each executed burst
	 *  spawns one independent one-shot instead of driving a looping component. */
	UPROPERTY()
	TArray<TObjectPtr<USoundBase>> ShotVariants;
	/** Round-robin index into ShotVariants. */
	int32 NextShotVariant = 0;
	/** Fallback burst used when none of the sfx_shot_* assets imported. */
	UPROPERTY()
	TObjectPtr<USoundBase> ShotFallback = nullptr;
	UPROPERTY()
	TObjectPtr<UCameraComponent> ViewCam = nullptr;
	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> ArmsPoseMesh = nullptr;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> ArmsVM = nullptr;
	/** Downloaded PSX-style first-person arms/rifle rig. When present this replaces
	 *  the Manny/static-mesh viewmodel while the hidden body still casts shadows. */
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> ExternalArmsMesh = nullptr;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> ExternalRifleMesh = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsBaseAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsWalkAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsRunAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsFireAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsReloadAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalRifleBaseAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalRifleFireAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalRifleReloadAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> CurrentExternalArmsLoop = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> CurrentExternalRifleAnim = nullptr;
	bool bUseExternalFPSViewmodel = false;
	bool bViewmodelProbe = false;
	bool bViewmodelProbeTriggered = false;
	float ViewmodelProbeTime = 0.0f;
	float ExternalReloadArmsLength = 0.0f;
	float ExternalReloadRifleLength = 0.0f;
	float ExternalReloadSourceRate = 1.0f;
	FVector ExternalArmsBaseLoc = FVector::ZeroVector;
	FRotator ExternalArmsBaseRot = FRotator::ZeroRotator;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ArmsIdleAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ArmsJogAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> CurrentArmsAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ArmsFireAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ArmsReloadAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimMontage> ArmsFireMontage = nullptr;
	/** World-time until the fire clip keeps ownership of the pose. */
	double FireAnimUntil = 0.0;
	bool bFireHeld = false;
	bool bBarrelChecked = false;
	bool bSocketAttached = false;
	FName GripSocketName = NAME_None;
	bool bViewmodelCalibrated = false;
	float RifleScale = 1.0f;
	/** Muzzle tip in rifle-mesh local space (from imported bounds). */
	FVector MuzzleLocal = FVector::ZeroVector;
	/** Bounds center in mesh space; needed to reflect MuzzleLocal on flip. */
	FVector BoundsOrigin = FVector::ZeroVector;
	/** Magazine bounds centre in rifle-local space; rotation pivots here. */
	FVector MagazineCenterLocal = FVector::ZeroVector;
	int32 NextSoundIndex = 0;

	// Motion state: additive offsets on top of the rest pose.
	FVector RestLoc = FVector::ZeroVector;
	FRotator RestRot = FRotator::ZeroRotator;
	FVector Recoil = FVector::ZeroVector;
	FRotator RecoilRot = FRotator::ZeroRotator;
	float ReloadLeft = 0.0f;
	float ReloadTotal = 1.0f;
	float SwingLeft = 0.0f;
	float FireCooldown = 0.0f;
	float BeamLeft = 0.0f;
	float FlashLeft = 0.0f;
	float MuzzleFlash = 0.0f;
	float SwingHitApplied = -1.0f; // time at which swing damage lands
	float BobPhase = 0.0f;

	/** Plays one gunshot one-shot for a just-executed burst. */
	void PlayShotSound();
	void ExecuteShot(int32 BurstRounds);
	void PlayFireAnim();
	/** Launch one traveling tracer streak from the muzzle toward the impact. */
	void SpawnBeam(const FVector& From, const FVector& To);
	/** Advance the tracer pool (pure visual, zero cost when nothing is live). */
	void UpdateTracers(float DeltaTime);
	void ApplyMeleeDamage();
	void UpdateHudText();
	void UpdateViewmodel(float DeltaTime);
	void UpdateReloadMagazine();
	bool TrySetupExternalFPSViewmodel(UCameraComponent* Camera, USkeletalMeshComponent* MannyArmsMesh);
	void PlayExternalLocomotionLoop(UAnimationAsset* Anim);
	void UpdateExternalFPSViewmodel(float DeltaTime, float Speed, bool bSprinting);
	FVector GetVisualMuzzleLocation(const FVector& Fallback) const;

	// ---- Weapon flashlight helpers ----
	/** Create + register the visible weapon-light body under a rifle mesh
	 *  (static-mesh fallback or skeletal FPSPack rifle). Never fatal: a missing
	 *  SM_FlashlightAttachment asset only logs once. */
	void SetupFlashlightMesh(USceneComponent* ParentRifle, FName ParentBone,
		const FVector& LocalOffset, const FRotator& LocalRotation, float Scale);
	/** Apply on/off (visibility + log), starting the flicker-in when turning on. */
	void ApplyWeaponLightState(bool bEnabled, const TCHAR* Reason);
	/** Per-tick: day/night auto switching (hysteresis) + flicker-in timeline. */
	void UpdateWeaponLight(float DeltaTime);
};
