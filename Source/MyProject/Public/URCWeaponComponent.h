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

/** Weapon slots: 1 rifle, 2 knife, 3 grenade (Q quick-swaps rifle <-> knife). */
UENUM(BlueprintType)
enum class ERCWeaponSlot : uint8
{
	Rifle,
	Knife,
	Grenade
};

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

	// ---- Knife tuning ----
	/** Knife swing damage (upgraded from the old 40 bone-dry melee fallback). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife")
	float KnifeDamage = 70.0f;
	/** Knife reach (cm). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife")
	float KnifeRangeCm = 240.0f;
	/** Half-angle of the knife hit cone (deg). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife")
	float KnifeHalfAngleDeg = 60.0f;
	/** Swing duration (s); damage lands at 45% of it. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife")
	float KnifeSwingTime = 0.42f;
	/** Target overall knife length in hand (cm). The source FBX is authored in
	 *  the wrong units (measured extents 177.9 x 1441.6 x 287.8 cm = a 14 m
	 *  knife), so the viewmodel scale is DERIVED from the mesh bounds at
	 *  startup: DerivedScale = KnifeViewLengthCm / LongestExtent. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife", meta = (ClampMin = "1.0"))
	float KnifeViewLengthCm = 35.0f;
	/** Extra scale multiplier on top of the derived scale (tuning only). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife", meta = (ClampMin = "0.05"))
	float KnifeViewScale = 1.0f;
	/** Knife viewmodel orientation relative to the arms item bone.
	 *  Same Roll -90 as the rifle (the project's proven hand_item_r
	 *  convention, 0 translation).  Measured in camera space from the live
	 *  debug snapshot: the bone's +Z (which is mesh +Y after Roll -90) is the
	 *  rifle barrel direction (0.924,-0.032,0.38).  With Roll -90 the knife's
	 *  BLADE end (mesh -Y, the 22 cm side) points along that barrel-forward
	 *  axis, so the blade is in front of the fist.  Roll +90 (the old value)
	 *  mapped the 13 cm handle to forward and the blade to (-0.92,0.03,-0.38)
	 *  - i.e. BEHIND the camera - which is why the knife never showed. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife")
	FRotator KnifeMeshRotation = FRotator(0.0f, 0.0f, -90.0f);
	/** Manual nudge after the automatic grip solve (cm, component space).
	 *  Default lifts the knife ~10 cm toward camera-up and ~8 cm forward
	 *  (bone-local (0.8, 6.2, 11.2) measured against the bone basis) so the
	 *  blade tip sits in the bottom-right of the 85 deg FP view instead of
	 *  just under the bottom edge. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife")
	FVector KnifeGripNudge = FVector(0.8f, 6.2f, 11.2f);
	/** Blade direction in CAMERA space (X fwd, Y right, Z up). The FP knife is
	 *  no longer socketed on the (off-screen) right hand: every tick its world
	 *  transform is solved so the mesh-local grip centre sits on the visible
	 *  LEFT hand grip point and the blade points along this direction. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife")
	FVector KnifeHeldBladeDirCam = FVector(0.6f, 0.15f, 0.78f);
	/** Camera-space X hint for the knife orientation solve (thin axis). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife")
	FVector KnifeHeldXHintCam = FVector(-0.5f, 1.0f, 0.0f);
	/** Mesh-local grip centre along +Y (handle side) as a fraction of Extent.Y. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Knife", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float KnifeHeldGripFraction = 0.6f;

	// ---- Grenade tuning ----
	/** Grenades carried. Starts at 1; pickups call AddGrenades(). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "0"))
	int32 StartingGrenades = 1;
	/** Max grenades carried (pickups clamp to this). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "1"))
	int32 MaxGrenades = 6;
	/** Throw velocity (cm/s) forward + up arc. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeThrowSpeed = 1500.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeThrowUpSpeed = 320.0f;
	/** Fraction of the thrower's own velocity added to the throw (0..1). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GrenadeThrowInheritVelocity = 0.85f;
	/** Cap (cm/s) on the inherited run velocity so a sprint-jump cannot
	 *  double the throw distance. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "0.0"))
	float GrenadeThrowInheritCapCmS = 620.0f;
	/** Fuse (s) from RELEASE to blast. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeFuseSeconds = 3.0f;
	/** Blast radius (cm): damage falls off to 0 at this rim (10 m). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeBlastRadiusCm = 1000.0f;
	/** Inner lethal radius (cm): full damage inside it (4 m). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeInnerLethalRadiusCm = 400.0f;
	/** Bounciness on world geometry (0.35 = steel-cased grenade). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "0.0", ClampMax = "0.95"))
	float GrenadeRestitution = 0.35f;
	/** Blast knockback impulse at the centre (cm/s of added velocity). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "0.0"))
	float GrenadeKnockback = 900.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeMaxDamage = 300.0f;
	/** Pin-pull cue: reuses an existing imported 2D click (no new asset). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	FName GrenadePinPullCue = FName(TEXT("sfx_flashlight_click"));
	/** Pin-pull moment as a fraction of the throw timeline (after the windup). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GrenadePinPullFraction = 0.18f;
	/** Player self-damage multiplier inside the blast (0.5 = half). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeSelfDamageScale = 0.5f;
	/** Flash light: brief high-intensity point light at the blast. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeFlashIntensity = 400000.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeFlashDuration = 0.12f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeFlashRadiusCm = 3000.0f;
	/** Throw motion (s): the viewmodel arm dips then snaps forward. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade")
	float GrenadeThrowAnimTime = 0.45f;
	/** Authored FP arms throw clip play rate. The clips were authored with 2x
	 *  sub-frame keying, which DOUBLED their imported length (measured in UE:
	 *  GrenadeThrow2 3.0 s, KnifeIdle/GrenadeHold 4.0 s, Slash/Stab 1.167 s,
	 *  Draw 1.0 s, WeaponShift 0.833 s), so every rate is 2x the authored
	 *  speed to bring it back to the intended in-game timing.
	 *  2.8 on the 3.0 s throw => ~1.07 s in game. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "0.25"))
	float GrenadeThrowClipRate = 2.8f;
	/** Fraction of the throw clip at which the grenade actually leaves the hand
	 *  (0.39 = the authored release frame of FP_Arms_GrenadeThrow2). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Grenade", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GrenadeThrowReleaseFraction = 0.39f;

	// ---- Authored FPSPack arm-clip tuning (knife / grenade / slot shift) ----
	/** Knife slash clip (FP_Arms_KnifeSlash, imported length 1.167 s because
	 *  the 2x sub-frame keys doubled the timeline) play rate: 2.7 => 0.43 s.
	 *  Subtracting the 12-frame clean lead-in the playable sweep is ~0.31 s. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Clips", meta = (ClampMin = "0.25"))
	float KnifeSlashClipRate = 2.7f;
	/** Knife stab clip (imported 1.167 s) play rate: 2.3 => ~0.51 s. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Clips", meta = (ClampMin = "0.25"))
	float KnifeStabClipRate = 2.3f;
	/** Knife draw clip (imported 1.0 s) play rate: 2.2 => ~0.45 s. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Clips", meta = (ClampMin = "0.25"))
	float KnifeDrawClipRate = 2.2f;
	/** Fraction of the authored knife action at which the hit lands
	 *  (KnifeSlash 0.43, KnifeStab 0.50 - the authored contact frames). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Clips", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float KnifeSlashHitFraction = 0.43f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Clips", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float KnifeStabHitFraction = 0.5f;
	/** Generic lower-and-raise slot-shift clip (imported 0.833 s) play rate:
	 *  2.5 => ~0.33 s, the length of a quick weapon swap. */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Clips", meta = (ClampMin = "0.25"))
	float WeaponShiftClipRate = 2.5f;
	/** Loop play rate for the authored knife / grenade idle clips (imported
	 *  4.0 s because of the doubled timeline; 2.0 restores the 2 s breath). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Clips", meta = (ClampMin = "0.25"))
	float WeaponIdleClipRate = 2.0f;

	// ---- Bullet decals ----
	/** Decal size (cm) before jitter; permanent (lifetime 0, no fade). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Decal")
	float BulletDecalSizeCm = 14.0f;
	UPROPERTY(EditDefaultsOnly, Category = "RC|Weapon|Decal")
	float BulletDecalJitter = 0.25f;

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
	/** Currently equipped slot (1 rifle, 2 knife, 3 grenade). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	ERCWeaponSlot ActiveSlot = ERCWeaponSlot::Rifle;
	/** Grenades in the pouch. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Weapon")
	int32 GrenadeCount = 1;
	/** Body-side action cue (read by ARCPlayerCharacter so the world body — the
	 *  single WSR shadow caster — plays the matching clip). 0 none, 1 reload,
	 *  2 knife swing, 3 grenade throw. Serial increments on every request. */
	int32 WorldBodyActionKind = 0;
	int32 WorldBodyActionSerial = 0;
	float WorldBodyActionDuration = 0.0f;
	/** Queue a body-side clip for the current slot's action. */
	void QueueWorldBodyAction(int32 Kind, float Duration);

	// ---- Weapon slots (1/2/3 hard select, Q quick-swap rifle <-> knife) ----
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void SelectSlotRifle();
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void SelectSlotKnife();
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void SelectSlotGrenade();
	/** Q: toggle rifle <-> knife. */
	UFUNCTION(BlueprintCallable, Category = "RC|Weapon")
	void QuickSwapWeapon();
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Weapon")
	ERCWeaponSlot GetActiveSlot() const { return ActiveSlot; }
	/** Pickup contract: adds grenades (clamped to MaxGrenades). */
	void AddGrenades(int32 Count);
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Weapon")
	int32 GetGrenadeCount() const { return GrenadeCount; }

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
	/** Knife viewmodel (slot 2): attached to the arms item bone like the rifle. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> KnifeMesh = nullptr;
	/** Grenade viewmodel (slot 3): the armed grenade held in the hand. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GrenadeMesh = nullptr;
	/** Shared decal material + texture MIDs are not needed: decals use the
	 *  imported decal material asset directly. */
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> BulletDecalMaterial = nullptr;
	bool bDecalMaterialChecked = false;
	/** Throw motion timeline (s left); 0 = idle. */
	float GrenadeThrowLeft = 0.0f;
	/** Total length (s) of the current throw motion (procedural or clip). */
	float GrenadeThrowTotal = 0.0f;
	bool bGrenadeSpawnedThisThrow = false;
	/** Authored throw clip pending release: the grenade leaves the hand at the
	 *  release frame instead of at the button press. */
	bool bGrenadeThrowPending = false;
	float PendingGrenadeReleaseAt = 0.0f; // elapsed seconds of the throw timeline
	FVector PendingGrenadeOrigin = FVector::ZeroVector;
	FRotator PendingGrenadeRotation = FRotator::ZeroRotator;
	FVector PendingGrenadeVelocity = FVector::ZeroVector;
	/** True once the pin-pull cue fired for the current throw. */
	bool bGrenadePinPulled = false;
	/** While the throw clip runs and its right hand is visible, the in-hand
	 *  grenade is placed on the RIGHT hand and the procedural wiggle weight
	 *  drops to 0. */
	bool bThrowUsesRightHand = false;
	/** 0..1 procedural throw motion weight for the current throw (1 = the
	 *  authored clip is missing or its throwing hand is off screen). */
	float ThrowProceduralWeight = 0.0f;
	/** After the last grenade leaves the hand, the auto-slot-switch waits until
	 *  the throw completes (switching mid-clip put the rifle in front of the
	 *  throwing arms). */
	bool bPendingAfterThrowSwitch = false;
	ERCWeaponSlot PendingAfterThrowSlot = ERCWeaponSlot::Rifle;
	FString PendingAfterThrowReason;
	/** True while ExternalArmsMesh plays the authored throw clip (it holds the
	 *  pose until GrenadeThrowLeft runs out, then the locomotion loop resumes). */
	bool bExternalThrowAnimActive = false;
	/** Authored slot clips: knife idle / action, grenade hold, generic shift. */
	bool bExternalSlotClipActive = false;
	/** Seconds left of the current one-shot slot clip (knife slash/stab/draw,
	 *  weapon shift). 0 = the slot's idle loop (or the rifle locomotion). */
	float SlotClipLeft = 0.0f;
	float SlotClipTotal = 0.0f;
	/** True when the running slot clip is a knife action (slash or stab). */
	bool bSlotClipIsKnifeAction = false;
	/** Knife hit fraction for the current action (slash 0.43 / stab 0.50). */
	float SlotClipHitFraction = 0.0f;
	/** Set once the knife damage landed for the current action. */
	bool bSlotClipHitApplied = false;
	/** Next knife action: false = slash, true = stab (they alternate). */
	bool bNextKnifeActionStab = false;
	/** True while the slot-shift (lower-and-raise) clip runs. */
	bool bWeaponShiftActive = false;
	/** Slot the running physics/pose clip belongs to (invalidated on switch). */
	ERCWeaponSlot SlotClipSlot = ERCWeaponSlot::Rifle;
	/** Auto-switch bookkeeping: last slot we auto-left, so we don't loop. */
	ERCWeaponSlot LastAutoSwitchSlot = ERCWeaponSlot::Rifle;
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
	/** Authored grenade throw (FP_Arms_GrenadeThrow2, 1.5 s @ 24 fps; the
	 *  earlier FP_Arms_GrenadeThrow is kept as a fallback). Played one-shot
	 *  when the grenade is thrown. */
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsThrowAnim = nullptr;
	/** Authored knife idle loop (FP_Arms_KnifeIdle, 2.0 s). */
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsKnifeIdleAnim = nullptr;
	/** Authored knife slash / stab one-shots (0.583 s each). */
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsKnifeSlashAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsKnifeStabAnim = nullptr;
	/** Authored knife draw one-shot (0.5 s). */
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsKnifeDrawAnim = nullptr;
	/** Authored grenade-in-hand idle loop (FP_Arms_GrenadeHold, 2.0 s). */
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsGrenadeHoldAnim = nullptr;
	/** Authored generic lower-and-raise slot-shift (0.417 s). */
	UPROPERTY()
	TObjectPtr<UAnimationAsset> ExternalArmsWeaponShiftAnim = nullptr;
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
	/** Knife hit sweep (damage, range, cone from the Knife* tunables). */
	void ApplyKnifeDamage();
	void ApplyMeleeDamage();
	/** Equip a slot: swaps viewmodel visibility, cancels reload/aim as needed. */
	void SetActiveSlot(ERCWeaponSlot NewSlot, const TCHAR* Reason);
	/** Spawn + launch one grenade (consumes one from GrenadeCount). */
	bool ThrowGrenade();
	/** Spawn + launch the projectile actor (shared by immediate + clip release). */
	void SpawnThrownGrenade(const FVector& Start, const FRotator& Rot, const FVector& Velocity);
	/** Permanent bullet-hole decal at a world impact. Characters excluded. */
	void SpawnBulletDecal(const FHitResult& Hit);
	/** Per-tick: grenade throw motion + slot auto-switch bookkeeping. */
	void UpdateGrenadeThrow(float DeltaTime);
	/** Create + register the knife/grenade viewmodel meshes (once). */
	void SetupSlotViewmodels();
	/** Play a one-shot 2D cue through the audio bank (null-safe). */
	void PlayCue(const TCHAR* Cue, float Volume = 1.0f, float PitchJitter = 0.05f);
	void UpdateHudText();
	void UpdateViewmodel(float DeltaTime);
	void UpdateReloadMagazine();
	bool TrySetupExternalFPSViewmodel(UCameraComponent* Camera, USkeletalMeshComponent* MannyArmsMesh);
	void PlayExternalLocomotionLoop(UAnimationAsset* Anim);
	/** Authored slot-clip helpers (knife idle/action, grenade hold, shift). */
	UAnimationAsset* GetSlotIdleClip(ERCWeaponSlot Slot) const;
	/** Play a one-shot slot clip (authored). Duration = clipLength/rate. */
	float PlaySlotClip(UAnimationAsset* Anim, float Rate, ERCWeaponSlot Slot);
	/** Per-tick: advance the running one-shot slot clip + knife damage timing. */
	void UpdateSlotClip(float DeltaTime);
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
	/** World-space grip point of the visible LEFT hand (thumb/finger bone
	 *  midpoint, hand_l fallback). bOutValid=false when nothing is available. */
	FVector ComputeLeftHandGripWorld(bool& bOutValid) const;
	/** World-space grip point of the RIGHT hand when its authored throw clip
	 *  actually brings it into the camera frustum (bOutVisible=false when the
	 *  hand is off screen in the base pose, which is the usual case). */
	FVector ComputeRightHandGripWorld(bool& bOutValid, bool& bOutVisible) const;
	/** True when WorldPos is inside the camera frustum ahead of the eye. */
	bool IsInFirstPersonFrustum(const FVector& WorldPos) const;
	/** 0..1 procedural overhand-throw arm motion weight for the current throw:
	 *  1 when the authored clip is absent or its throwing hand never enters the
	 *  view, 0 when the clip genuinely shows the throw. Updated per tick. */
	void UpdateThrowArmVisibility();
	/** Per-tick: place the in-hand slot viewmodel (knife / idle grenade) on the
	 *  left-hand grip point with a camera-space authored orientation. Called
	 *  AFTER the arms transform (bob/swing) has been updated. During a throw the
	 *  grenade instead follows the throwing (right) hand while it is visible. */
	void UpdateHeldSlotViewmodel();
	/** Per-tick: -RCSlotShot=<knife|grenade|grenadethrow> self-verification. */
	void UpdateSlotShotProbe(float DeltaTime);
	/** -RCSlotShot= value parsed at startup (none => disabled). */
	FString SlotShotName;
	FString SlotShotRequested;
	float SlotShotTime = 0.0f;
	bool bSlotShotSelected = false;
	bool bSlotShotRequested = false;
	bool bSlotShotLogged = false;
	ERCWeaponSlot SlotShotSlot = ERCWeaponSlot::Knife;
	float SlotShotLogTime = 0.0f;
	/** -RCSlotShot=grenadethrow: select slot 3, throw, then screenshot at the
	 *  windup / release / explosion beats (RCThrow_1..3). */
	bool bSlotShotGrenadeThrow = false;
	bool bSlotShotThrown = false;
	int32 SlotShotThrowStage = 0;   // 0 = waiting to throw, 1..3 = beat taken
	float SlotShotThrowClock = 0.0f;
	/** Elapsed seconds on the throw timeline captured at ThrowGrenade(). */
	float SlotShotThrowReleaseAt = 0.5f;
	/** Original grenade attachment, restored once the throw clip finishes. */
	bool bGrenadeOrigAttachSaved = false;
	FVector GrenadeOrigRelLoc = FVector::ZeroVector;
	FRotator GrenadeOrigRelRot = FRotator::ZeroRotator;
	bool bGrenadeOrigAttachedToBone = false;
};
