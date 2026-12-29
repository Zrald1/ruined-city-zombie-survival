// Ruined City Level 1 -- S1 player implementation.
// UE 5.9 APIs (web-verified): CharacterMovement crouch/speeds, Enhanced Input
// BindAction, TakeDamage signature, GetSubsystem<T>, Execute_ interface calls.

#include "RCPlayerCharacter.h"
#include "RCGameMode.h" // S3 death route: HandlePlayerDeath (checkpoint rule).
#include "Engine/DamageEvents.h" // FDamageEvent (Die cause tags, FPointDamageEvent).

// S1-stealth-owned headers (integrated by parent; see S1-SEAM notes in .h).
#include "RCNoiseSubsystem.h" // URCNoiseSubsystem::EmitNoise + ERCNoiseSource
#include "RCCoverZone.h"      // ARCCoverZone::IsHiddenFor
#include "URCBalanceData.h"
#include "URCWeaponComponent.h" // laser rifle component
#include "RCSafeZone.h"         // auto-spawned sanctuary beacon
#include "RCMirror.h"           // spawn mirror: see own armed body
#include "RCObjectiveManager.h" // LayoutMetersToWorld for the beacon spot
#include "RCGameAudio.h"         // sample-based voice/sfx bank
#include "RCZombieCharacter.h"   // bite attribution in TakeDamage
#include "RC.h"                 // LogRC
#include "Kismet/GameplayStatics.h"
#include "KismetAnimationLibrary.h"

// S1-feel-owned headers (M2/M4 glue: input pull, camera drive, footsteps).
#include "Engine/GameInstance.h"
#include "RCInputBuilder.h"
#include "RCCameraManager.h"
#include "RCFootstepComponent.h"    // URCBalanceData tuning values

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformFileManager.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimationAsset.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "InputAction.h"
#include "InputActionValue.h"

namespace
{
	// S1-SEAM: maps our locomotion to the stealth-owned ERCNoiseSource enum.
	// All locomotion is Player-sourced; gait rides on radius/intensity.
	ERCNoiseSource RCToNoiseSource(ERCLocomotion Locomotion)
	{
		switch (Locomotion)
		{
		case ERCLocomotion::Crouch: return ERCNoiseSource::Player;
		case ERCLocomotion::Sprint: return ERCNoiseSource::Player;
		case ERCLocomotion::Walk:
		case ERCLocomotion::Still:
		default:                   return ERCNoiseSource::Player;
		}
	}
}

ARCPlayerCharacter::ARCPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// Capsule: 34 cm radius, 176 cm tall; crouched 60 cm half-height.
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	// FPS-template ownership split: hide the capsule-attached world body from
	// the owning camera (otherwise the camera sits inside a giant torso), while
	// the separate camera-attached FirstPersonArmsMesh provides visible limbs.
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetMesh()->bEnableUpdateRateOptimizations = false;
	GetMesh()->SetRelativeLocationAndRotation(FVector(-20.f, 0.f, -96.f), FRotator(0.f, -90.f, 0.f));

	// Visible body: full-body locomotion mesh + existing unarmed anim blueprint.
	// The head is hidden so the first-person camera does not clip inside it;
	// arms, torso, legs, and feet remain visible when looking down.
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> PlayerBodyMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (PlayerBodyMesh.Succeeded())
	{
		GetMesh()->SetSkeletalMesh(PlayerBodyMesh.Object);
	}
	static ConstructorHelpers::FClassFinder<UAnimInstance> PlayerBodyAnim(
		TEXT("/Game/Variant_Shooter/Anims/ABP_TP_Rifle.ABP_TP_Rifle_C"));
	if (PlayerBodyAnim.Succeeded())
	{
		GetMesh()->SetAnimInstanceClass(PlayerBodyAnim.Class);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ARCPlayerCharacter: ABP_Unarmed missing; player body will use reference pose."));
	}

	// Locomotion baselines (PRD m/s -> cm/s); refreshed by UpdateGroundSpeed().
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->NavAgentProps.bCanCrouch = true;
	Move->SetCrouchedHalfHeight(60.f);
	Move->MaxWalkSpeed = WalkSpeedMps * 100.f;
	Move->MaxWalkSpeedCrouched = CrouchSpeedMps * 100.f;
	Move->JumpZVelocity = 550.f; // "jump per feel" (PRD); tuned in playtest.
	Move->AirControl = 0.2f;

	// Dedicated first-person mesh: UE 5.9 FPS-template hierarchy.
	FirstPersonArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonArmsMesh"));
	FirstPersonArmsMesh->SetupAttachment(GetMesh());
	FirstPersonArmsMesh->SetOnlyOwnerSee(true);
	FirstPersonArmsMesh->SetOwnerNoSee(false);
	FirstPersonArmsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonArmsMesh->bCastDynamicShadow = false;
	FirstPersonArmsMesh->CastShadow = false;
	FirstPersonArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonArmsMesh->SetVisibility(true);
	FirstPersonArmsMesh->SetHiddenInGame(false);
	FirstPersonArmsMesh->bRenderInMainPass = true;
	FirstPersonArmsMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	FirstPersonArmsMesh->bEnableUpdateRateOptimizations = false;
	FirstPersonArmsMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	// Use the editor-derived arms-only copy of the original Manny mesh. Because
	// it is stripped in import data rather than round-tripped through Blender,
	// it keeps the exact skeleton/bind pose needed by the rifle animations.
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> FirstPersonStrippedMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_FPArmsSkin.SKM_Manny_FPArmsSkin"));
	const bool bUseStrippedFirstPersonMesh = FirstPersonStrippedMesh.Succeeded();
	if (bUseStrippedFirstPersonMesh)
	{
		FirstPersonArmsMesh->SetSkeletalMesh(FirstPersonStrippedMesh.Object);
		FirstPersonArmsMesh->SetForcedLOD(1);
	}
	else if (PlayerBodyMesh.Succeeded())
	{
		FirstPersonArmsMesh->SetSkeletalMesh(PlayerBodyMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MannyFPHeadLegsMat(
		TEXT("/Game/Characters/Mannequins/Materials/Manny/M_Manny_01_FPArms.M_Manny_01_FPArms"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MannyFPTorsoMat(
		TEXT("/Game/Characters/Mannequins/Materials/Manny/M_Manny_02_FPArms.M_Manny_02_FPArms"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MannyHeadLegsMat(
		TEXT("/Game/Characters/Mannequins/Materials/Manny/MI_Manny_01_New.MI_Manny_01_New"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MannyTorsoMat(
		TEXT("/Game/Characters/Mannequins/Materials/Manny/MI_Manny_02_New.MI_Manny_02_New"));
	if (bUseStrippedFirstPersonMesh)
	{
		if (MannyHeadLegsMat.Succeeded())
		{
			FirstPersonArmsMesh->SetMaterial(0, MannyHeadLegsMat.Object);
		}
		if (MannyTorsoMat.Succeeded())
		{
			FirstPersonArmsMesh->SetMaterial(1, MannyTorsoMat.Object);
		}
	}
	else
	{
		if (MannyFPHeadLegsMat.Succeeded())
		{
			FirstPersonArmsMesh->SetMaterial(0, MannyFPHeadLegsMat.Object);
		}
		else if (MannyHeadLegsMat.Succeeded())
		{
			FirstPersonArmsMesh->SetMaterial(0, MannyHeadLegsMat.Object);
		}
		if (MannyFPTorsoMat.Succeeded())
		{
			FirstPersonArmsMesh->SetMaterial(1, MannyFPTorsoMat.Object);
		}
		else if (MannyTorsoMat.Succeeded())
		{
			FirstPersonArmsMesh->SetMaterial(1, MannyTorsoMat.Object);
		}
	}
	static ConstructorHelpers::FClassFinder<UAnimInstance> FirstPersonAnim(
		TEXT("/Game/Variant_Shooter/Anims/ABP_FP_Weapon.ABP_FP_Weapon_C"));
	if (FirstPersonAnim.Succeeded())
	{
		FirstPersonArmsMesh->SetAnimInstanceClass(FirstPersonAnim.Class);
	}
	else if (PlayerBodyAnim.Succeeded())
	{
		FirstPersonArmsMesh->SetAnimInstanceClass(PlayerBodyAnim.Class);
	}

	// Exact UE 5.9 first-person-template camera: child of the FP mesh head
	// socket. This keeps the camera aligned with the copy-pose first-person rig.
	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(FirstPersonArmsMesh, FName("head"));
	// Start with Epic's exact head-socket camera, then apply a small
	// camera-space Counter-Strike viewmodel offset: slightly back, right, and
	// up. Measured hand positions were too close/high (right hand ~19 cm from
	// the lens); this makes the rifle smaller, lower, and closer to the crosshair
	// without breaking the official animation blueprint relationship.
	const FVector TemplateCameraLoc(-2.8f, 5.89f, 0.0f);
	const FRotator TemplateCameraRot(0.0f, 90.0f, -90.0f);
	const FVector ViewmodelCameraOffset(-18.0f, 5.0f, 6.0f);
	FirstPersonCamera->SetRelativeLocationAndRotation(
		TemplateCameraLoc + TemplateCameraRot.RotateVector(ViewmodelCameraOffset),
		TemplateCameraRot);
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->bEnableFirstPersonFieldOfView = true;
	FirstPersonCamera->bEnableFirstPersonScale = true;
	// Kuptchi's authored Blender view uses an 18 mm lens (~83 deg horizontal).
	// A 70 deg viewmodel FOV made the hands/rifle loom far larger than authored.
	FirstPersonCamera->FirstPersonFieldOfView = 85.0f;
	FirstPersonCamera->FirstPersonScale = 0.6f;
	// The official Variant_Shooter animation blueprint casts the owner to
	// TP_FirstPerson/ShooterCharacter and reads these two component properties.
	FirstPersonMesh = FirstPersonArmsMesh;
	FirstPersonCameraComponent = FirstPersonCamera;

	ArmsAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("ArmsAnchor"));
	ArmsAnchor->SetupAttachment(FirstPersonCamera);
	ArmsAnchor->SetRelativeLocation(FVector(30.f, 0.f, -2.f));

	// M4 fix: distance-timed footstep events (S4 audio binds OnFootstep/OnLanded).
	CreateDefaultSubobject<URCFootstepComponent>(TEXT("Footsteps"));

	// Start weapon: laser rifle viewmodel + ammo/melee rules.
	Weapon = CreateDefaultSubobject<URCWeaponComponent>(TEXT("Weapon"));

	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	bUseControllerRotationYaw = true;

	// S5 fix: Move/Look from the project's template assets (the BP assignments
	// these members expected do not exist on a pure C++ pawn -- this was why
	// WASD/mouse were dead while runtime actions like jump worked).
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveAsset(
		TEXT("/Game/Input/Actions/IA_Move.IA_Move"));
	if (MoveAsset.Succeeded())
	{
		MoveAction = MoveAsset.Object;
	}
	static ConstructorHelpers::FObjectFinder<UInputAction> LookAsset(
		TEXT("/Game/Input/Actions/IA_Look.IA_Look"));
	if (LookAsset.Succeeded())
	{
		LookAction = LookAsset.Object;
	}
	static ConstructorHelpers::FObjectFinder<UInputAction> MouseLookAsset(
		TEXT("/Game/Input/Actions/IA_MouseLook.IA_MouseLook"));
	if (MouseLookAsset.Succeeded())
	{
		MouseLookAction = MouseLookAsset.Object;
	}
}

void ARCPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	Stamina = MaxStamina;
	UpdateGroundSpeed();
	LandedDelegate.AddDynamic(this, &ARCPlayerCharacter::HandleLanded);
	// Gate on controller TYPE, not IsLocallyControlled: in a standalone
	// (NM_Standalone) game IsLocalPlayerController() is true for EVERY
	// controller including our AI squad clones, which would send clones
	// down the FP-viewmodel path and attach rifles to hidden arms meshes.
	if (IsPlayerControlled())
	{
		if (Weapon)
		{
			Weapon->SetupViewmodel(FirstPersonCamera, FirstPersonArmsMesh);
		}
		// SetupViewmodel owns the visibility of FirstPersonArmsMesh. Re-enabling
		// it here re-showed the legacy Manny overlay after the external FPS-pack
		// setup had hidden it, producing two overlapping pairs of arms.
		// Per-launch debug capture: one text file under Saved/RCDebug/ with
		// camera/hand/body/gun direction snapshots every ~0.5 s.
		const FString Dir = FPaths::ProjectSavedDir() / TEXT("RCDebug");
		IFileManager::Get().MakeDirectory(*Dir, true);
		DebugLogPath = Dir / FDateTime::Now().ToString(TEXT("RCDebug_%Y%m%d_%H%M%S.txt"));
		FFileHelper::SaveStringToFile(
			TEXT("t | camLoc | camFwd | bodyFwd | meshFwd | handR_cs | handL_cs | bodyHandR_cs | vmRifleFwd+dot+loc_cs | cloneRifleFwd+dot+loc_cs | external FPSPack item/magazine camera-space verification\n"),
			*DebugLogPath);
		UE_LOG(LogRC, Log, TEXT("DebugLog: %s"), *DebugLogPath);
	}
	// Armed third-person body for EVERY character, player included — the
	// exact same pipeline as the squad clones: poseable overlay + socketed
	// rifle + hand IK. On the player it is owner-invisible so only the
	// shadow shows; clones render it fully.
	bCloneVisual = true;
	if (!IsPlayerControlled() && FirstPersonArmsMesh)
	{
		FirstPersonArmsMesh->SetVisibility(false);
	}
	// The visible body is a poseable copy: a plain skeletal mesh cannot
	// accept runtime bone writes, so the left-hand grip IK is solved on
	// this overlay each frame while the hidden source plays the clips.
	ClonePoseMesh = NewObject<UPoseableMeshComponent>(this, TEXT("ClonePoseMesh"));
	if (USkeletalMesh* Manny = Cast<USkeletalMesh>(StaticLoadObject(
		USkeletalMesh::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"))))
	{
		ClonePoseMesh->SetSkeletalMesh(Manny);
	}
	ClonePoseMesh->RegisterComponent();
	ClonePoseMesh->AttachToComponent(GetRootComponent(),
		FAttachmentTransformRules(EAttachmentRule::KeepRelative, true));
	ClonePoseMesh->SetRelativeTransform(GetMesh()->GetRelativeTransform());
	// ClonePoseMesh is the ONLY body shadow caster: the source GetMesh() is
	// hidden (SetVisibility(false) below) so it renders nothing, including
	// into the depth pass. Explicit flags make the poseable's shadow certain
	// for the owner (OwnerNoSee hides pixels, CastHiddenShadow keeps depth).
	ClonePoseMesh->SetCastShadow(true);
	// Same Nanite ownership trap as CloneRifle below (see that comment): a
	// Nanite skeletal mesh with bOwnerNoSee would drop out of the owner's
	// shadow. SKM_Manny_Simple is non-Nanite today; the flag keeps it that way.
	ClonePoseMesh->SetForceDisableNanite(true);
	GetMesh()->SetVisibility(false);
	// Rifle lives on the VISIBLE poseable copy, not the hidden source mesh —
	// a child of a SetVisibility(false) parent can lose its own shadow in
	// the depth pass. Explicit shadow flags make the gun silhouette certain.
	CloneRifle = URCWeaponComponent::AttachRifleToBody(ClonePoseMesh, this);
	if (CloneRifle)
	{
		CloneRifle->SetCastShadow(true);
		// SM_Rifle is a NANITE static mesh. For Nanite primitives the engine's
		// NaniteOwnershipVisibilitySceneExtension (Renderer/Private/
		// NaniteOwnershipVisibilitySceneExtension.cpp) builds a per-primary-view
		// hidden bitmask for any proxy with bOwnerNoSee/bOnlyOwnerSee, and
		// NaniteInstanceCulling.usf (both main and shadow passes, shadow views
		// inherit SceneRendererPrimaryViewId from their primary view) culls it
		// with `continue`. So a Nanite bOwnerNoSee primitive casts NO shadow for
		// its owner even with bCastHiddenShadow=true — which is exactly why the
		// player's gun shadow vanished once the ShadowRifle duplicate was removed.
		// Rendering this component through the non-Nanite fallback proxy opts it
		// back into the regular FPrimitiveSceneProxy::IsShadowCast() path where
		// CastsHiddenShadow() trumps bOwnerNoSee. SM_Rifle has a 100% fallback,
		// so the shadow silhouette is unchanged.
		CloneRifle->SetForceDisableNanite(true);
	}
	if (IsPlayerControlled())
	{
		// Player's world body: Epic's WorldSpaceRepresentation setup. ONE
		// coherent body + held item cast the owner's shadow and appear in the
		// mirror; the engine forces OwnerNoSee=true and CastHiddenShadow=false
		// for WSR primitives, which is the combination Virtual Shadow Maps
		// needs to see a player's own shadow. SetFirstPersonPrimitiveType
		// refreshes the render state, so the flags are applied in one place.
		ClonePoseMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
		ClonePoseMesh->SetCastShadow(true);
		if (CloneRifle)
		{
			CloneRifle->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
			CloneRifle->SetCastShadow(true);
		}
		// Body-side held items (knife / grenade) + the initial slot state.
		SetupWorldShadowItems();
		bWorldShadowSlotValid = false;
		if (Weapon)
		{
			ApplyWorldShadowSlot(Weapon->GetActiveSlot(), TEXT("spawn"));
		}
	}
	CloneIdleAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS")));
	CloneJogAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jog/MF_Rifle_Jog_Fwd.MF_Rifle_Jog_Fwd")));
	// ABP_TP_Rifle owns the world-body weapon locomotion. Direct PlayAnimation
	// here would replace that anim blueprint with a single clip.
	// Big mirror at spawn: the player's armed third-person body is
	// owner-hidden for the camera but NOT for the reflection view, so the
	// mirror shows the main character exactly like the squad clones.
	if (IsPlayerControlled())
	if (UWorld* World = GetWorld())
	{
		const FVector Ahead = GetActorLocation() + GetActorForwardVector() * 380.0f;
		FVector Floor = Ahead;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Ahead + FVector(0.0f, 0.0f, 200.0f),
			Ahead - FVector(0.0f, 0.0f, 500.0f), ECC_Visibility))
		{
			Floor = Hit.ImpactPoint;
		}
		else
		{
			Floor.Z = GetActorLocation().Z - 90.0f;
		}
		FVector ToPlayer = GetActorLocation() - Floor;
		ToPlayer.Z = 0.0f;
		World->SpawnActor<ARCMirror>(ARCMirror::StaticClass(), Floor, ToPlayer.Rotation());
	}
	// Safe zone: one green beacon at the river-gate end (the destination the
	// player runs to); zombies never attack inside. Placed beyond the exit
	// marker so the win is already registered before the sanctuary is reached.
	if (IsPlayerControlled())
	if (UWorld* World = GetWorld())
	{
		if (UGameplayStatics::GetActorOfClass(World, ARCSafeZone::StaticClass()) == nullptr)
		{
			const FVector SafeSpot = ARCObjectiveManager::LayoutMetersToWorld(216.0f, 7.0f);
			if (ARCSafeZone* Zone = World->SpawnActor<ARCSafeZone>(SafeSpot, FRotator::ZeroRotator))
			{
				UE_LOG(LogRC, Log, TEXT("Safe zone spawned at %s"), *Zone->GetActorLocation().ToString());
			}
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(4115, 8.0f, FColor::Green,
					TEXT("REACH THE GREEN BEACON -- zombies cannot hurt you inside the SAFE ZONE"));
			}
		}
	}
}

void ARCPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bDead)
	{
		UpdateSprintAndStamina(DeltaSeconds);
		// M4 fix: drive the feel-owned camera manager (sprint FOV + trauma pump).
		if (APlayerController* PC = Cast<APlayerController>(Controller))
		{
			if (ARCCameraManager* CamMan = Cast<ARCCameraManager>(PC->PlayerCameraManager))
			{
				CamMan->SetSprinting(bSprinting);
			}
		}
		UpdateGroundSpeed();
		UpdateFootsteps(DeltaSeconds);
		UpdateInteractTarget();
	}
	if (IsPlayerControlled() && !DebugLogPath.IsEmpty())
	{
		DebugLogTimer += DeltaSeconds;
		if (DebugLogTimer >= 0.5f)
		{
			DebugLogTimer = 0.f;
			EmitDebugSnapshot();
		}
	}
	// World-body slot/animation sync + body one-shot clips (player only).
	if (IsPlayerControlled())
	{
		UpdateWorldShadow();
	}
	// Clone pose swap: authored rifle hold, jog clip while moving. The fire
	// clip owns the pose during its window; the rifle/IK below keep running.
	if (bCloneVisual && GetMesh())
	{
		// Locomotion silhouette comes from the body anim blueprint
		// (ABP_TP_Rifle in the rifle slot, ABP_Unarmed for knife/grenade);
		// ClonePoseMesh + CloneRifle/WorldShadowKnife/WorldShadowGrenade are
		// the single WorldSpaceRepresentation shadow caster set for the
		// player, and the same body is what the mirror reflects.
		// Copy the pose every frame, including during reload, so the visible
		// body and its shadow do not freeze while the IK is suspended.
		if (ClonePoseMesh)
		{
			ClonePoseMesh->CopyPoseFromSkeletalComponent(GetMesh());
		}
		// (world-body slot/animation sync and body clips are driven from
		// UpdateWorldShadow(), called by the weapon component above)
		// Seat the support hand on the real rifle rather than an actor-forward
		// approximation. SM_Rifle's barrel/handguard runs along local +Y, so
		// the guard point is derived from the socketed weapon transform itself.
		// Rifle slot only: the knife / grenade slots carry no left-hand rifle IK.
		const bool bRifleInHands = !Weapon || Weapon->GetActiveSlot() == ERCWeaponSlot::Rifle;
		if (ClonePoseMesh && CloneRifle && bRifleInHands && !(Weapon && Weapon->bReloading))
		{
			const FVector BarrelFwd = CloneRifle->GetRightVector().GetSafeNormal();
			const FVector BarrelUp = CloneRifle->GetUpVector().GetSafeNormal();
			const FVector GuardW = CloneRifle->GetComponentLocation()
				+ BarrelFwd * 25.0f + BarrelUp * 3.0f;
			URCWeaponComponent::SolveLeftHandGrip(GetMesh(), ClonePoseMesh,
				GuardW, BarrelFwd, GetActorUpVector(), false);
		}

	}
}

// ---- Player world shadow (Epic first-person rendering) --------------------
// ONE coherent world-space body casts the owner's shadow and appears in the
// mirror: ClonePoseMesh (the body) + the active held item, both
// EFirstPersonPrimitiveType::WorldSpaceRepresentation. There is no separate
// shadow body and no camera-space shadow twin any more.

void ARCPlayerCharacter::SetupWorldShadowItems()
{
	if (!IsPlayerControlled())
	{
		return;
	}
	// Body-side anim blueprints: ABP_TP_Rifle for the rifle slot (current
	// behaviour), ABP_Unarmed for knife / grenade.
	if (UClass* RifleABP = StaticLoadClass(UAnimInstance::StaticClass(), nullptr,
		TEXT("/Game/Variant_Shooter/Anims/ABP_TP_Rifle.ABP_TP_Rifle_C")))
	{
		RifleBodyAnimClass = RifleABP;
	}
	if (UClass* UnarmedABP = StaticLoadClass(UAnimInstance::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")))
	{
		UnarmedBodyAnimClass = UnarmedABP;
	}
	else
	{
		UnarmedBodyAnimClass = RifleBodyAnimClass;
		UE_LOG(LogRC, Warning, TEXT("WorldShadow: ABP_Unarmed missing; body keeps ABP_TP_Rifle for all slots"));
	}
	CurrentBodyAnimClass = RifleBodyAnimClass;
	// World-body one-shot clips.
	BodyReloadAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Reload.MM_Rifle_Reload")));
	BodyKnifeAttackAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01")));
	BodyGrenadeThrowAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02")));

	// Held items on the world body's right hand. WorldSpaceRepresentation so
	// they cast the owner's shadow (the engine forces OwnerNoSee=true and
	// CastHiddenShadow=false for WSR primitives).
	auto MakeHandItem = [this](const TCHAR* AssetPath, const TCHAR* Name) -> UStaticMeshComponent*
	{
		UPoseableMeshComponent* Body = ClonePoseMesh;
		if (!Body)
		{
			return nullptr;
		}
		UStaticMesh* Mesh = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, AssetPath));
		if (!Mesh)
		{
			return nullptr;
		}
		FName Socket = TEXT("hand_r");
		if (!Body->DoesSocketExist(Socket))
		{
			if (Body->DoesSocketExist(TEXT("weapon_r")))
			{
				Socket = TEXT("weapon_r");
			}
			else
			{
				Socket = NAME_None;
			}
		}
		UStaticMeshComponent* Item = NewObject<UStaticMeshComponent>(this, Name);
		Item->SetStaticMesh(Mesh);
		Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Item->SetGenerateOverlapEvents(false);
		Item->SetMobility(EComponentMobility::Movable);
		AddInstanceComponent(Item);
		Item->RegisterComponent();
		Item->AttachToComponent(Body,
			FAttachmentTransformRules(EAttachmentRule::SnapToTarget, true), Socket);
		// Real-world scale: the knife source FBX is in wrong units (see
		// URCWeaponComponent::SetupSlotViewmodels); derive the same scale.
		const FBoxSphereBounds B = Mesh->GetBounds();
		const FVector Ext = B.BoxExtent;
		const float Longest = FMath::Max3(Ext.X, Ext.Y, Ext.Z);
		float Scale = 1.0f;
		if (FCString::Stricmp(Name, TEXT("WorldShadowKnife")) == 0)
		{
			Scale = Longest > KINDA_SMALL_NUMBER ? 35.0f / (2.0f * Longest) : 1.0f;
		}
		else if (Longest > 500.0f)
		{
			// Any other far-out-of-scale asset: normalise to a 30 cm item.
			Scale = 30.0f / (2.0f * Longest);
		}
		Item->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Item->SetRelativeScale3D(FVector(Scale));
		Item->SetCastShadow(true);
		Item->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
		Item->SetVisibility(false);
		UE_LOG(LogRC, Log, TEXT("WorldShadow: item=%s mesh=%s bone=%s scale=%.4f"),
			Name, *Mesh->GetName(),
			Socket.IsNone() ? TEXT("<root>") : *Socket.ToString(), Scale);
		return Item;
	};
	WorldShadowKnife = MakeHandItem(
		TEXT("/Game/RuinedCity/Weapons/SM_Knife.SM_Knife"), TEXT("WorldShadowKnife"));
	WorldShadowGrenade = MakeHandItem(
		TEXT("/Game/RuinedCity/Weapons/SM_Mk2Grenade.SM_Mk2Grenade"), TEXT("WorldShadowGrenade"));
	UE_LOG(LogRC, Log, TEXT("WorldShadow: items knife=%d grenade=%d reload=%d knifeClip=%d throwClip=%d"),
		WorldShadowKnife ? 1 : 0, WorldShadowGrenade ? 1 : 0,
		BodyReloadAnim ? 1 : 0, BodyKnifeAttackAnim ? 1 : 0, BodyGrenadeThrowAnim ? 1 : 0);
}

void ARCPlayerCharacter::ApplyWorldShadowSlot(ERCWeaponSlot Slot, const TCHAR* Reason)
{
	if (!IsPlayerControlled())
	{
		return;
	}
	WorldShadowSlot = Slot;
	bWorldShadowSlotValid = true;
	const bool bRifle = (Slot == ERCWeaponSlot::Rifle);
	const bool bKnife = (Slot == ERCWeaponSlot::Knife);
	const bool bGrenade = (Slot == ERCWeaponSlot::Grenade);

	// The held item on the world body follows the slot. A hidden item must
	// also stop casting: WSR already forces CastHiddenShadow=false, and we
	// gate CastShadow on visibility so nothing hidden can enter the depth pass.
	if (CloneRifle)
	{
		CloneRifle->SetVisibility(bRifle);
		CloneRifle->SetCastShadow(bRifle);
		CloneRifle->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	}
	if (WorldShadowKnife)
	{
		WorldShadowKnife->SetVisibility(bKnife);
		WorldShadowKnife->SetCastShadow(bKnife);
	}
	if (WorldShadowGrenade)
	{
		WorldShadowGrenade->SetVisibility(bGrenade);
		WorldShadowGrenade->SetCastShadow(bGrenade);
	}

	// Body animation matches the slot: rifle keeps ABP_TP_Rifle, knife and
	// grenade use the unarmed locomotion blueprint. Never swap while a body
	// one-shot clip owns the pose (the swap resumes after it ends).
	if (!bBodyActionActive && GetMesh())
	{
		UClass* Desired = bRifle ? RifleBodyAnimClass.Get() : UnarmedBodyAnimClass.Get();
		if (Desired && Desired != CurrentBodyAnimClass.Get())
		{
			CurrentBodyAnimClass = Desired;
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			GetMesh()->SetAnimInstanceClass(Desired);
		}
	}

	const TCHAR* SlotName = bRifle ? TEXT("rifle") : (bKnife ? TEXT("knife") : TEXT("grenade"));
	const TCHAR* ItemName = bRifle ? TEXT("CloneRifle") : (bKnife ? TEXT("SM_Knife") : TEXT("SM_Mk2Grenade"));
	const bool bUsingUnarmed = UnarmedBodyAnimClass && CurrentBodyAnimClass == UnarmedBodyAnimClass;
	const TCHAR* AnimName = (bRifle || !bUsingUnarmed) ? TEXT("ABP_TP_Rifle") : TEXT("ABP_Unarmed");
	// One line per slot change so the lead can verify from the log.
	UE_LOG(LogRC, Log, TEXT("WorldShadow: slot=%s item=%s anim=%s wsr=%d (%s)"),
		SlotName, ItemName, AnimName,
		(ClonePoseMesh && ClonePoseMesh->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::WorldSpaceRepresentation) ? 1 : 0,
		Reason ? Reason : TEXT("?"));
}

void ARCPlayerCharacter::PlayWorldBodyAction(UAnimationAsset* Clip, float PlayRate)
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body || !Clip)
	{
		return;
	}
	// Single-node one-shot on the world body. Additive clips evaluate as a
	// broken standalone delta, so skip them.
	if (const UAnimSequence* Seq = Cast<UAnimSequence>(Clip))
	{
		if (Seq->IsValidAdditive())
		{
			UE_LOG(LogRC, Warning, TEXT("WorldShadow: %s is additive - skipped on body"), *Clip->GetName());
			return;
		}
	}
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Body->SetPlayRate(FMath::Max(0.05f, PlayRate));
	Body->PlayAnimation(Clip, false);
	Body->SetPosition(0.0f, false);
	UE_LOG(LogRC, Log, TEXT("WorldShadow: body action=%s rate=%.2f"), *Clip->GetName(), PlayRate);
}

void ARCPlayerCharacter::UpdateWorldShadow()
{
	if (!IsPlayerControlled() || !Weapon)
	{
		return;
	}
	// 1. Slot change (kept in sync with the weapon component's own funnel).
	const ERCWeaponSlot Slot = Weapon->GetActiveSlot();
	if (!bWorldShadowSlotValid || Slot != WorldShadowSlot)
	{
		ApplyWorldShadowSlot(Slot, TEXT("sync"));
	}
	// 2. Body one-shot clip cues from the weapon component.
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Weapon->WorldBodyActionSerial != LastWorldBodyActionSerial)
	{
		LastWorldBodyActionSerial = Weapon->WorldBodyActionSerial;
		UAnimationAsset* Clip = nullptr;
		float PlayRate = 1.0f;
		switch (Weapon->WorldBodyActionKind)
		{
		case 1: // rifle reload
			Clip = BodyReloadAnim;
			break;
		case 2: // knife swing
			Clip = BodyKnifeAttackAnim;
			break;
		case 3: // grenade throw
			Clip = BodyGrenadeThrowAnim;
			break;
		default:
			break;
		}
		if (Clip && Weapon->WorldBodyActionDuration > 0.0f)
		{
			// Match the clip length to the FP action duration.
			const float ClipLen = Cast<UAnimSequence>(Clip) ? Cast<UAnimSequence>(Clip)->GetPlayLength() : 0.0f;
			if (ClipLen > 0.05f)
			{
				PlayRate = FMath::Clamp(ClipLen / Weapon->WorldBodyActionDuration, 0.5f, 3.0f);
			}
			PlayWorldBodyAction(Clip, PlayRate);
			BodyActionUntil = Now + Weapon->WorldBodyActionDuration;
			bBodyActionActive = true;
		}
	}
	// 3. Finish the clip: hand the pose back to the slot's blueprint.
	if (bBodyActionActive && Now >= BodyActionUntil)
	{
		bBodyActionActive = false;
		if (USkeletalMeshComponent* Body = GetMesh())
		{
			UClass* Desired = (WorldShadowSlot == ERCWeaponSlot::Rifle)
				? RifleBodyAnimClass.Get() : UnarmedBodyAnimClass.Get();
			if (Desired)
			{
				CurrentBodyAnimClass = Desired;
				Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
				Body->SetAnimInstanceClass(Desired);
			}
		}
	}
}

void ARCPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC)
	{
		return; // No EnhancedInput component; bindings attach when present.
	}
	// M2 fix: pull runtime actions from the feel-owned builder when the
	// editor/BP left them null (stage-1 "no .uasset" runtime-IMC contract).
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URCInputBuilder* Builder = GI->GetSubsystem<URCInputBuilder>())
		{
			if (SprintAction == nullptr) SprintAction = Builder->GetSprintAction();
			if (CrouchToggleAction == nullptr) CrouchToggleAction = Builder->GetCrouchToggleAction();
			if (CrouchHoldAction == nullptr) CrouchHoldAction = Builder->GetCrouchHoldAction();
			if (JumpAction == nullptr) JumpAction = Builder->GetJumpAction();
			if (InteractAction == nullptr) InteractAction = Builder->GetInteractAction();
			if (FireAction == nullptr) FireAction = Builder->GetFireAction();
			if (ReloadAction == nullptr) ReloadAction = Builder->GetReloadAction();
			if (AimAction == nullptr) AimAction = Builder->GetAimAction();
			if (FlashlightAction == nullptr) FlashlightAction = Builder->GetFlashlightAction();
			if (SelectRifleAction == nullptr) SelectRifleAction = Builder->GetSelectRifleAction();
			if (SelectKnifeAction == nullptr) SelectKnifeAction = Builder->GetSelectKnifeAction();
			if (SelectGrenadeAction == nullptr) SelectGrenadeAction = Builder->GetSelectGrenadeAction();
			if (QuickSwapWeaponAction == nullptr) QuickSwapWeaponAction = Builder->GetQuickSwapWeaponAction();
		}
	}
	// Every bind is null-safe: missing assets (assigned in editor/BP) skip cleanly.
	if (MoveAction)         EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ARCPlayerCharacter::HandleMove);
	if (LookAction)         EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &ARCPlayerCharacter::HandleLook);
	if (MouseLookAction)    EIC->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &ARCPlayerCharacter::HandleLook);
	if (SprintAction)
	{
		EIC->BindAction(SprintAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleSprintStarted);
		EIC->BindAction(SprintAction, ETriggerEvent::Completed, this, &ARCPlayerCharacter::HandleSprintCompleted);
	}
	if (CrouchToggleAction) EIC->BindAction(CrouchToggleAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleCrouchToggle);
	if (CrouchHoldAction)
	{
		EIC->BindAction(CrouchHoldAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleCrouchHoldStarted);
		EIC->BindAction(CrouchHoldAction, ETriggerEvent::Completed, this, &ARCPlayerCharacter::HandleCrouchHoldCompleted);
	}
	if (JumpAction)
	{
		EIC->BindAction(JumpAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleJumpStarted);
		EIC->BindAction(JumpAction, ETriggerEvent::Completed, this, &ARCPlayerCharacter::HandleJumpCompleted);
	}
	if (InteractAction)     EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleInteractStarted);
	// Started/Completed hold-model: burst audio runs exactly while LMB is down.
	if (FireAction)
	{
		EIC->BindAction(FireAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleFireStarted);
		EIC->BindAction(FireAction, ETriggerEvent::Completed, this, &ARCPlayerCharacter::HandleFireCompleted);
		EIC->BindAction(FireAction, ETriggerEvent::Canceled, this, &ARCPlayerCharacter::HandleFireCompleted);
	}
	if (ReloadAction)       EIC->BindAction(ReloadAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleReload);
	if (AimAction)
	{
		// Toggle scope: one RMB press zooms in, the next press zooms out.
		EIC->BindAction(AimAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleAimStarted);
	}
	// F: toggle the gun-mounted flashlight (runtime action from URCInputBuilder).
	if (FlashlightAction)
	{
		EIC->BindAction(FlashlightAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleFlashlightToggle);
	}
	// 1/2/3 hard-select weapon slots; Q quick-swaps rifle <-> knife.
	if (SelectRifleAction)
	{
		EIC->BindAction(SelectRifleAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleSelectRifle);
	}
	if (SelectKnifeAction)
	{
		EIC->BindAction(SelectKnifeAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleSelectKnife);
	}
	if (SelectGrenadeAction)
	{
		EIC->BindAction(SelectGrenadeAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleSelectGrenade);
	}
	if (QuickSwapWeaponAction)
	{
		EIC->BindAction(QuickSwapWeaponAction, ETriggerEvent::Started, this, &ARCPlayerCharacter::HandleQuickSwapWeapon);
	}
}

void ARCPlayerCharacter::HandleFire(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->TryFire();
	}
}

void ARCPlayerCharacter::HandleFireStarted(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->SetFireHeld(true);
	}
}

void ARCPlayerCharacter::HandleFireCompleted(const FInputActionValue& Value)
{
	if (Weapon)
	{
		Weapon->SetFireHeld(false);
	}
}

void ARCPlayerCharacter::HandleReload(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->TryReload();
	}
}

void ARCPlayerCharacter::HandleAimStarted(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->SetAiming(!Weapon->IsAiming());
	}
}

void ARCPlayerCharacter::HandleFlashlightToggle(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->ToggleWeaponLight();
	}
}

void ARCPlayerCharacter::HandleSelectRifle(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->SelectSlotRifle();
	}
}

void ARCPlayerCharacter::HandleSelectKnife(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->SelectSlotKnife();
	}
}

void ARCPlayerCharacter::HandleSelectGrenade(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->SelectSlotGrenade();
	}
}

void ARCPlayerCharacter::HandleQuickSwapWeapon(const FInputActionValue& Value)
{
	if (!bDead && Weapon)
	{
		Weapon->QuickSwapWeapon();
	}
}


float ARCPlayerCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (bDead || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	Health = FMath::Clamp(Health - DamageAmount, 0.f, MaxHealth);
	OnHealthChanged.Broadcast(Health);
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		if (Cast<ARCZombieCharacter>(DamageCauser) != nullptr)
		{
			// Bitten: wet bite + screamed "bitten" line.
			Audio->Play2D(FName(TEXT("sfx_bite")), 1.0f, 0.05f);
			Audio->Play2D(FName(TEXT("vo_bitten")), 1.0f, 0.02f);
		}
		else
		{
			Audio->Play2D(FName(TEXT("vo_hurt")), 1.0f, 0.03f);
		}
	}
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (ARCCameraManager* CamMan = Cast<ARCCameraManager>(PC->PlayerCameraManager))
		{
			CamMan->AddTrauma(FMath::Clamp(0.35f + DamageAmount / 80.f, 0.35f, 0.9f));
			CamMan->AddPunch(FMath::Clamp(DamageAmount * 0.08f, 1.5f, 5.0f));
			CamMan->StartCameraFade(FMath::Clamp(0.35f + DamageAmount / 150.f, 0.35f, 0.72f),
				0.0f, 0.48f, FLinearColor(0.48f, 0.005f, 0.0f, 1.0f), false, false);
		}
	}
	if (Health <= 0.f)
	{
		Die(EventInstigator, DamageCauser, DamageEvent);
	}
	return DamageAmount;
}

void ARCPlayerCharacter::ApplyBalanceData(const URCBalanceData* Data)
{
	if (!Data)
	{
		return;
	}
	WalkSpeedMps = Data->WalkSpeed;
	SprintSpeedMps = Data->SprintSpeed;
	CrouchSpeedMps = Data->CrouchSpeed;
	MaxHealth = (float)Data->MaxHP;
	StaminaDrainRate = (Data->StaminaSprintTime > 0.f) ? (MaxStamina / Data->StaminaSprintTime) : StaminaDrainRate;
	StaminaRegenRate = (Data->StaminaRegenTime > 0.f) ? (MaxStamina / Data->StaminaRegenTime) : StaminaRegenRate;
	ExhaustDuration = Data->ExhaustSlowTime;
	NoiseCrouchM = Data->NoiseCrouch;
	NoiseWalkM = Data->NoiseWalk;
	NoiseSprintM = Data->NoiseSprint;
	Health = FMath::Clamp(Health, 0.f, MaxHealth);
	Stamina = FMath::Clamp(Stamina, 0.f, MaxStamina);
	UpdateGroundSpeed();
}

bool ARCPlayerCharacter::IsHiddenFromAI() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// Overlap capsule vs ARCCoverZone volumes; any zone granting hidden wins.
	// (const_cast: IsHiddenFor takes AActor*; it performs a read-only test.)
	TArray<AActor*> Overlaps;
	GetOverlappingActors(Overlaps, ARCCoverZone::StaticClass());
	for (AActor* Other : Overlaps)
	{
		if (const ARCCoverZone* Zone = Cast<ARCCoverZone>(Other))
		{
			if (Zone->IsHiddenFor(const_cast<ARCPlayerCharacter*>(this)))
			{
				return true;
			}
		}
	}
	return false;
}

bool ARCPlayerCharacter::IsLoud() const
{
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (bSprinting && !bIsCrouched && !IsHiddenFromAI())
	{
		return true;
	}
	return bLastNoiseLoud && (Now - LastNoiseTime) < 1.f;
}

ERCLocomotion ARCPlayerCharacter::GetLocomotion() const
{
	if (bIsCrouched)
	{
		return ERCLocomotion::Crouch;
	}
	if (bSprinting)
	{
		return ERCLocomotion::Sprint;
	}
	return GetVelocity().Size2D() > 50.f ? ERCLocomotion::Walk : ERCLocomotion::Still;
}

FText ARCPlayerCharacter::GetInteractPrompt() const
{
	if (CurrentInteractTarget && CurrentInteractTarget->Implements<URCInteractable>())
	{
		return IRCInteractable::Execute_InteractPrompt(CurrentInteractTarget);
	}
	return FText::GetEmpty();
}

void ARCPlayerCharacter::TryInteract()
{
	if (bDead || !CurrentInteractTarget)
	{
		return;
	}
	if (CurrentInteractTarget->Implements<URCInteractable>())
	{
		IRCInteractable::Execute_OnInteract(CurrentInteractTarget, this);
	}
}

void ARCPlayerCharacter::Heal(float Amount)
{
	if (bDead || Amount <= 0.f || Health >= MaxHealth)
	{
		return;
	}
	Health = FMath::Clamp(Health + Amount, 0.f, MaxHealth);
	OnHealthChanged.Broadcast(Health);
}

// ---- Input handlers ----

void ARCPlayerCharacter::HandleMove(const FInputActionValue& Value)
{
	if (bDead)
	{
		return;
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller || Axis.IsNearlyZero())
	{
		return;
	}
	const FRotator YawRot(0.f, Controller->GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y), Axis.X);
}

void ARCPlayerCharacter::HandleLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (Axis.IsNearlyZero())
	{
		return;
	}
	// Sensitivity/inversion live in the feel-owned IMC modifiers.
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void ARCPlayerCharacter::HandleSprintStarted(const FInputActionValue& /*Value*/)
{
	if (bDead || bExhausted)
	{
		return;
	}
	bWantsSprint = true;
	// Sprinting stands up from a toggled crouch (held Ctrl keeps crouch).
	if (bCrouchToggled)
	{
		bCrouchToggled = false;
		ApplyCrouchState();
	}
}

void ARCPlayerCharacter::HandleSprintCompleted(const FInputActionValue& /*Value*/)
{
	bWantsSprint = false;
}

void ARCPlayerCharacter::HandleCrouchToggle(const FInputActionValue& /*Value*/)
{
	if (bDead || bCrouchHeld)
	{
		return; // Physical hold wins over the C toggle.
	}
	bCrouchToggled = !bCrouchToggled;
	if (bCrouchToggled)
	{
		bWantsSprint = false;
	}
	ApplyCrouchState();
}

void ARCPlayerCharacter::HandleCrouchHoldStarted(const FInputActionValue& /*Value*/)
{
	if (bDead)
	{
		return;
	}
	bCrouchHeld = true;
	bWantsSprint = false;
	ApplyCrouchState();
}

void ARCPlayerCharacter::HandleCrouchHoldCompleted(const FInputActionValue& /*Value*/)
{
	bCrouchHeld = false;
	ApplyCrouchState();
}

void ARCPlayerCharacter::HandleJumpStarted(const FInputActionValue& /*Value*/)
{
	if (bDead || !CanJump())
	{
		return;
	}
	Jump();
	EmitLocomotionNoise(ERCLocomotion::Walk, 0.25f); // soft shuffle on takeoff.
}

void ARCPlayerCharacter::HandleJumpCompleted(const FInputActionValue& /*Value*/)
{
	StopJumping();
}

void ARCPlayerCharacter::HandleInteractStarted(const FInputActionValue& /*Value*/)
{
	TryInteract();
}

void ARCPlayerCharacter::HandleLanded(const FHitResult& /*Hit*/)
{
	if (bDead)
	{
		return;
	}
	EmitLocomotionNoise(bIsCrouched ? ERCLocomotion::Crouch : ERCLocomotion::Walk, 0.6f);
}

// ---- Movement internals ----

void ARCPlayerCharacter::ApplyCrouchState()
{
	if (bCrouchToggled || bCrouchHeld)
	{
		Crouch();
	}
	else
	{
		UnCrouch();
	}
}

void ARCPlayerCharacter::UpdateGroundSpeed()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}
	float WalkCm = WalkSpeedMps * 100.f;
	if (bExhausted)
	{
		WalkCm *= ExhaustSlowMultiplier; // EXHAUSTED 15 s slow (stage-1).
	}
	Move->MaxWalkSpeed = bSprinting ? SprintSpeedMps * 100.f : WalkCm;
	Move->MaxWalkSpeedCrouched = CrouchSpeedMps * 100.f;
}

void ARCPlayerCharacter::UpdateSprintAndStamina(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;

	// Exhaust countdown: sprint blocked until it clears; re-press required after.
	if (bExhausted)
	{
		ExhaustTimeLeft -= DeltaSeconds;
		if (ExhaustTimeLeft <= 0.f)
		{
			bExhausted = false;
			ExhaustTimeLeft = 0.f;
		}
	}

	// Sprint needs: key held + forward motion + grounded + stamina + no crouch/exhaust.
	bool bCanSprint = bWantsSprint && !bIsCrouched && !bExhausted && Stamina > 0.f;
	if (bCanSprint)
	{
		const FVector Vel = GetVelocity();
		const bool bMoving = Vel.Size2D() > 50.f && !GetCharacterMovement()->IsFalling();
		bool bForward = true;
		if (Controller && bMoving)
		{
			const FRotator YawRot(0.f, Controller->GetControlRotation().Yaw, 0.f);
			const FVector Fwd = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
			bForward = FVector::DotProduct(Vel.GetSafeNormal2D(), Fwd) > 0.2f;
		}
		bCanSprint = bMoving && bForward;
	}
	bSprinting = bCanSprint;
	if (bSprinting && !bWasSprinting)
	{
		// Sprint start: occasional effort line (bank chance roll gates it).
		if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
		{
			Audio->Play2D(FName(TEXT("vo_run")), 0.9f, 0.02f);
		}
	}
	bWasSprinting = bSprinting;

	static bool bLoggedSprint = false;
	if (bSprinting != bLoggedSprint)
	{
		bLoggedSprint = bSprinting;
		UE_LOG(LogTemp, Log, TEXT("Sprint: %s wants=%d crouch=%d exhaust=%d stam=%.0f"),
			bSprinting ? TEXT("ON") : TEXT("off"), (int)bWantsSprint,
			(int)bIsCrouched, (int)bExhausted, Stamina);
	}

	if (bSprinting)
	{
		Stamina = FMath::Max(0.f, Stamina - StaminaDrainRate * DeltaSeconds);
		LastSprintTime = Now;
		OnStaminaChanged.Broadcast(Stamina, bExhausted);
		if (Stamina <= 0.f)
		{
			StartExhausted();
		}
	}
	else if (Stamina < MaxStamina && (Now - LastSprintTime) > StaminaRegenDelay)
	{
		Stamina = FMath::Min(MaxStamina, Stamina + StaminaRegenRate * DeltaSeconds);
		OnStaminaChanged.Broadcast(Stamina, bExhausted);
	}
}

void ARCPlayerCharacter::UpdateFootsteps(float DeltaSeconds)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move || Move->IsFalling())
	{
		return;
	}
	const float Speed = GetVelocity().Size2D();
	if (Speed < 50.f)
	{
		return;
	}
	const ERCLocomotion Gait = GetLocomotion();
	const float StrideM = (Gait == ERCLocomotion::Crouch) ? StrideCrouchM
		: (Gait == ERCLocomotion::Sprint)                 ? StrideSprintM
														  : StrideWalkM;
	DistanceSinceStep += (Speed * DeltaSeconds) / 100.f; // cm travelled -> m.
	if (DistanceSinceStep >= StrideM)
	{
		DistanceSinceStep = 0.f;
		EmitLocomotionNoise(Gait == ERCLocomotion::Still ? ERCLocomotion::Walk : Gait);
	}
}

void ARCPlayerCharacter::UpdateInteractTarget()
{
	AActor* Best = nullptr;
	float BestDist = InteractRangeM * 100.f; // m -> cm.
	if (FirstPersonCamera)
	{
		const FVector Start = FirstPersonCamera->GetComponentLocation();
		const FVector End = Start + FirstPersonCamera->GetForwardVector() * BestDist;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RCInteractTrace), false, this);
		TArray<FHitResult> Hits;
		// Interactables must overlap-or-block ECC_Visibility (levelgen contract).
		if (GetWorld()->SweepMultiByChannel(Hits, Start, End, FQuat::Identity,
			ECC_Visibility, FCollisionShape::MakeSphere(30.f), Params))
		{
			for (const FHitResult& Hit : Hits)
			{
				AActor* Candidate = Hit.GetActor();
				if (!Candidate || Candidate == this || !Candidate->Implements<URCInteractable>())
				{
					continue;
				}
				if (Hit.Distance < BestDist)
				{
					Best = Candidate;
					BestDist = Hit.Distance;
				}
			}
		}
	}
	if (Best != CurrentInteractTarget)
	{
		CurrentInteractTarget = Best;
		OnInteractTargetChanged.Broadcast(Best);
	}
}

void ARCPlayerCharacter::EmitLocomotionNoise(ERCLocomotion Locomotion, float IntensityOverride)
{
	float RadiusM = NoiseWalkM;
	float Intensity = NoiseIntensityWalk;
	switch (Locomotion)
	{
	case ERCLocomotion::Crouch:
		RadiusM = NoiseCrouchM;
		Intensity = NoiseIntensityCrouch;
		break;
	case ERCLocomotion::Sprint:
		RadiusM = NoiseSprintM;
		Intensity = NoiseIntensitySprint;
		break;
	default:
		break;
	}
	if (IntensityOverride >= 0.f)
	{
		Intensity = IntensityOverride;
	}

	UWorld* World = GetWorld();
	if (World)
	{
		LastNoiseTime = World->GetTimeSeconds();
		bLastNoiseLoud = (Locomotion == ERCLocomotion::Sprint);
		// Frozen call: radius in METERS (subsystem converts to cm for the hearing report).
		if (URCNoiseSubsystem* Noise = World->GetSubsystem<URCNoiseSubsystem>())
		{
			Noise->EmitNoiseFromInstigator(GetActorLocation(), RadiusM, Intensity, RCToNoiseSource(Locomotion), this);
		}
	}
	OnFootstep.Broadcast(GetActorLocation(), RadiusM * 100.f, bIsCrouched);
}

void ARCPlayerCharacter::StartExhausted()
{
	bExhausted = true;
	bWantsSprint = false; // force re-press after the 15 s slow.
	bSprinting = false;
	ExhaustTimeLeft = ExhaustDuration;
	OnStaminaChanged.Broadcast(Stamina, true);
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		Audio->Play2D(FName(TEXT("vo_tired")), 1.0f, 0.02f);
	}
}

void ARCPlayerCharacter::Die(AController* /*EventInstigator*/, AActor* DamageCauser, const FDamageEvent& DamageEvent)
{
	bDead = true;
	bWantsSprint = false;
	bSprinting = false;
	bCrouchToggled = false;
	bCrouchHeld = false;
	bWasSprinting = false;
	CurrentInteractTarget = nullptr;
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		Audio->Play2D(FName(TEXT("vo_death")), 1.0f, 0.02f);
	}

	// Cause tag: prefer the damage type, fall back to the killer's class name.
	FName Cause = NAME_None;
	if (DamageEvent.DamageTypeClass)
	{
		Cause = DamageEvent.DamageTypeClass->GetFName();
	}
	else if (DamageCauser)
	{
		Cause = DamageCauser->GetClass()->GetFName();
	}
	if (Cause == NAME_None)
	{
		Cause = TEXT("Unknown");
	}

	FText Hint = FText::FromString(TEXT("Death-school entry unlocks here in S5 -- check the bestiary."));
	const FString CauseStr = Cause.ToString();
	if (CauseStr.Contains(TEXT("Fall")))
	{
		Hint = FText::FromString(TEXT("Falls are loud and lethal -- crouch near ledges, take the stairs."));
	}
	else if (CauseStr.Contains(TEXT("Trap")) || CauseStr.Contains(TEXT("Sniper"))
		|| CauseStr.Contains(TEXT("Gas")) || CauseStr.Contains(TEXT("Crane"))
		|| CauseStr.Contains(TEXT("Wire")) || CauseStr.Contains(TEXT("Canal")))
	{
		Hint = FText::FromString(TEXT("Traps telegraph before they kill -- watch for paint, wires, and hum."));
	}
	else if (CauseStr.Contains(TEXT("Zombie")))
	{
		Hint = FText::FromString(TEXT("The horde hears sprinting 28 m out -- crouch, break sight, go quiet."));
	}

	DeathPayload.CauseTag = Cause;
	DeathPayload.Killer = DamageCauser;
	DeathPayload.DeathLocation = GetActorLocation();
	DeathPayload.TimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	DeathPayload.HintText = Hint;
	OnPlayerDied.Broadcast(DeathPayload);

	// Freeze the body for the death screen; S5 death-school UI takes over input.
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->DisableMovement();
	}
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		DisableInput(PC);
	}

	// S3: route death through the game mode hardcore rule (checkpoint respawn).
	if (ARCGameMode* GM = GetWorld()->GetAuthGameMode<ARCGameMode>())
	{
		GM->HandlePlayerDeath(Controller);
	}
}

void ARCPlayerCharacter::RespawnAtCheckpoint(FVector Location, FRotator Rotation)
{
	// Mirror of Die(): restore everything death tore down.
	bDead = false;
	Health = MaxHealth;
	Stamina = MaxStamina;
	bExhausted = false;
	bWantsSprint = false;
	bSprinting = false;
	DeathPayload = FRCDeathPayload();
	SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetMovementMode(MOVE_Walking);
	}
	if (IsCrouched())
	{
		UnCrouch();
	}
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		EnableInput(PC);
	}
	OnHealthChanged.Broadcast(Health);
	OnStaminaChanged.Broadcast(Stamina, false);
}

void ARCPlayerCharacter::EmitDebugSnapshot()
{
	UCameraComponent* Cam = FirstPersonCamera;
	if (!Cam || !GetWorld())
	{
		return;
	}
	const FTransform CamXf = Cam->GetComponentTransform();
	const FTransform CamInv = CamXf.Inverse();
	const FVector CamLoc = CamXf.GetLocation();
	const FVector CamFwd = CamXf.GetRotation().GetForwardVector();
	const FVector BodyFwd = GetActorForwardVector();
	const FVector MeshFwd = GetMesh() ? GetMesh()->GetForwardVector() : FVector::ZeroVector;

	auto BoneCamSpace = [&CamInv](USkinnedMeshComponent* M, FName Bone) -> FVector
	{
		return M ? CamInv.TransformPosition(
			M->GetSocketTransform(Bone).GetLocation()) : FVector::ZeroVector;
	};
	const FVector HandRCS = BoneCamSpace(FirstPersonArmsMesh, TEXT("hand_r"));
	const FVector HandLCS = BoneCamSpace(FirstPersonArmsMesh, TEXT("hand_l"));
	USkinnedMeshComponent* ArmsPose = Weapon
		? Cast<USkinnedMeshComponent>(Weapon->GetArmsPoseable()) : nullptr;
	const FVector PoseHandRCS = BoneCamSpace(ArmsPose, TEXT("hand_r"));
	const FString PoseState = FString::Printf(TEXT("vis=%d tick=%d boundsR=%.0f loc_cs=%s"),
		ArmsPose ? ArmsPose->IsVisible() : -1,
		ArmsPose && ArmsPose->IsComponentTickEnabled() ? 1 : -1,
		ArmsPose ? ArmsPose->Bounds.SphereRadius : -1.f,
		ArmsPose ? *CamInv.TransformPosition(
			ArmsPose->GetComponentLocation()).ToCompactString() : TEXT("na"));
	const FVector BodyHandRCS = BoneCamSpace(GetMesh(), TEXT("hand_r"));

	UStaticMeshComponent* VmRifle = Weapon ? Weapon->GetViewmodelRifle() : nullptr;
	const FVector VmFwd = VmRifle ? VmRifle->GetForwardVector() : FVector::ZeroVector;
	const float VmDot = VmRifle ? FVector::DotProduct(VmFwd, CamFwd) : 0.f;
	const FVector VmLoc = VmRifle ? CamInv.TransformPosition(
		VmRifle->GetComponentLocation()) : FVector::ZeroVector;
	const FVector ClFwd = CloneRifle ? CloneRifle->GetForwardVector() : FVector::ZeroVector;
	const float ClDot = CloneRifle ? FVector::DotProduct(ClFwd, CamFwd) : 0.f;
	const FVector ClLoc = CloneRifle ? CamInv.TransformPosition(
		CloneRifle->GetComponentLocation()) : FVector::ZeroVector;

	USkeletalMeshComponent* ExtArms = Weapon ? Weapon->GetExternalArmsViewmodel() : nullptr;
	USkeletalMeshComponent* ExtRifle = Weapon ? Weapon->GetExternalRifleViewmodel() : nullptr;
	const FVector ExtItemRCS = BoneCamSpace(ExtArms, TEXT("hand_item_r"));
	const FVector ExtHandRCS = BoneCamSpace(ExtArms, TEXT("hand_r"));
	const FVector ExtHandLCS = BoneCamSpace(ExtArms, TEXT("hand_l"));
	const FVector ExtMagCS = BoneCamSpace(ExtRifle, TEXT("Magazine"));
	const FVector ExtFrontCS = BoneCamSpace(ExtRifle, TEXT("FrontSight"));
	const FVector ExtRifleLocCS = ExtRifle ? CamInv.TransformPosition(
		ExtRifle->GetComponentLocation()) : FVector::ZeroVector;
	const FString ExtState = FString::Printf(
		TEXT("ext=%d armsVis=%d rifleVis=%d itemR_cs=%s extHandR_cs=%s extHandL_cs=%s mag_cs=%s front_cs=%s extRifleLoc_cs=%s"),
		Weapon && Weapon->UsesExternalFPSViewmodel() ? 1 : 0,
		ExtArms ? ExtArms->IsVisible() : -1,
		ExtRifle ? ExtRifle->IsVisible() : -1,
		*ExtItemRCS.ToCompactString(), *ExtHandRCS.ToCompactString(), *ExtHandLCS.ToCompactString(),
		*ExtMagCS.ToCompactString(), *ExtFrontCS.ToCompactString(), *ExtRifleLocCS.ToCompactString());

	const FString Line = FString::Printf(
		TEXT("%.1f | camLoc=%s | camFwd=%s | bodyFwd=%s | meshFwd=%s | handR_cs=%s | handL_cs=%s | bodyHandR_cs=%s | vmRifleFwd=%s dot=%.2f loc_cs=%s | cloneRifleFwd=%s dot=%.2f loc_cs=%s | poseHandR_cs=%s pose=%s | %s\n"),
		GetWorld()->GetTimeSeconds(),
		*CamLoc.ToCompactString(), *CamFwd.ToCompactString(),
		*BodyFwd.ToCompactString(), *MeshFwd.ToCompactString(),
		*HandRCS.ToCompactString(), *HandLCS.ToCompactString(),
		*BodyHandRCS.ToCompactString(),
		*VmFwd.ToCompactString(), VmDot, *VmLoc.ToCompactString(),
		*ClFwd.ToCompactString(), ClDot, *ClLoc.ToCompactString(),
		*PoseHandRCS.ToCompactString(), *PoseState, *ExtState);

	if (IFileHandle* H = FPlatformFileManager::Get().GetPlatformFile()
		.OpenWrite(*DebugLogPath, /*bAppend=*/true))
	{
		const FTCHARToUTF8 Utf8(*Line);
		H->Write(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		delete H;
	}
}
