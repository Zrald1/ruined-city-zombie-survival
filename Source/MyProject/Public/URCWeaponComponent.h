// Ruined City -- laser rifle weapon component: hitscan fire, 30/mag x 5 mags,
// melee swing fallback when bone dry, procedural viewmodel motion.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "URCWeaponComponent.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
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
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BeamMesh = nullptr;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> MuzzleLight = nullptr;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BeamMID = nullptr;
	UPROPERTY()
	TObjectPtr<USoundBase> ShotSounds[2] = { nullptr, nullptr };
	UPROPERTY()
	TObjectPtr<UAudioComponent> FireAudio = nullptr;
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

	void ExecuteShot(int32 BurstRounds);
	void PlayFireAnim();
	void SpawnBeam(const FVector& From, const FVector& To);
	void ApplyMeleeDamage();
	void UpdateHudText();
	void UpdateViewmodel(float DeltaTime);
	void UpdateReloadMagazine();
	bool TrySetupExternalFPSViewmodel(UCameraComponent* Camera, USkeletalMeshComponent* MannyArmsMesh);
	void PlayExternalLocomotionLoop(UAnimationAsset* Anim);
	void UpdateExternalFPSViewmodel(float DeltaTime, float Speed, bool bSprinting);
	FVector GetVisualMuzzleLocation(const FVector& Fallback) const;
};
