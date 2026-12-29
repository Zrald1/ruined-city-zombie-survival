// Ruined City -- laser rifle weapon component implementation.
#include "URCWeaponComponent.h"

#include "RCPlayerCharacter.h"
#include "RCZombieCharacter.h"
#include "RCNoiseSubsystem.h"
#include "RCNoiseTypes.h"
#include "RCGameAudio.h"
#include "RCDayNightCycle.h"
#include "RC.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/DecalActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "RCGrenadeProjectile.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "KismetAnimationLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimationAsset.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/DamageEvents.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

URCWeaponComponent::URCWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void URCWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
	RoundsInMag = MagazineSize;
	ReserveRounds = SpareMagazines * MagazineSize;
}

void URCWeaponComponent::SetupViewmodel(UCameraComponent* Camera, USkeletalMeshComponent* ArmsMesh)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Camera || RifleMesh != nullptr)
	{
		return;
	}
	ViewCam = Camera;
	bUseExternalFPSViewmodel = false;
	// Gunfire is per-burst one-shot playback: the burst is the atomic audible
	// fire event, so each executed burst spawns an independent one-shot with
	// random pitch instead of driving a looping component (the old loop had a
	// dead gap baked into its tail and could silently stop mid-hold).
	static const TCHAR* const ShotAssetPaths[] = {
		TEXT("/Game/RuinedCity/Audio/sfx_shot_1.sfx_shot_1"),
		TEXT("/Game/RuinedCity/Audio/sfx_shot_2.sfx_shot_2"),
		TEXT("/Game/RuinedCity/Audio/sfx_shot_3.sfx_shot_3"),
	};
	for (const TCHAR* Path : ShotAssetPaths)
	{
		if (USoundBase* Shot = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, Path)))
		{
			ShotVariants.Add(Shot);
		}
	}
	if (ShotVariants.Num() > 0)
	{
		UE_LOG(LogRC, Log, TEXT("WeaponViewmodel: gunfire = %d per-shot variants (sfx_shot_*)"),
			ShotVariants.Num());
	}
	else
	{
		// Synthesized burst overlap fallback until the shot assets are imported.
		ShotFallback = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr,
			TEXT("/Game/RuinedCity/Weapons/LaserRifle/AudioSynth/rc_laser_burst.rc_laser_burst")));
		UE_LOG(LogRC, Warning,
			TEXT("WeaponViewmodel: sfx_shot_* missing; gunfire falls back to rc_laser_burst"));
	}

	RifleMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("LaserRifleVM"));
	RifleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RifleMesh->SetCastShadow(false);
	RifleMesh->SetOnlyOwnerSee(true);
	RifleMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	Owner->AddInstanceComponent(RifleMesh);
	// Held look: parent to a hand/weapon socket on the FP arms so the rifle
	// rides the same animation the hands play. Camera attach is the fallback.
	FName GripSocket = NAME_None;
	if (ArmsMesh)
	{
		// ik_hand_gun is the dedicated weapon bone the MM rifle anims pose the
		// gun around -> attach there first so rifle + hands share one anchor.
		static const TCHAR* Candidates[] = {
			TEXT("HandGrip_R"), TEXT("weapon_r"), TEXT("ik_hand_gun"),
			TEXT("GripPoint"), TEXT("hand_r"), TEXT("weapon_socket"), TEXT("handSocket") };
		for (const TCHAR* Name : Candidates)
		{
			if (ArmsMesh->DoesSocketExist(Name))
			{
				GripSocket = Name;
				break;
			}
		}
	}
	if (GripSocket != NAME_None)
	{
		RifleMesh->SetupAttachment(ArmsMesh, GripSocket);
		bSocketAttached = true;
		GripSocketName = GripSocket;
	}
	else
	{
		RifleMesh->SetupAttachment(Camera);
	}
	RifleMesh->RegisterComponent();
	// ik_hand_gun is the correctly animated weapon bone, but unlike the
	// HandGrip_R socket it has no authored weapon alignment. Preserve the
	// proven HandGrip_R alignment as a constant local offset while parenting
	// to ik_hand_gun, so idle alignment stays intact and reload/item motion is
	// driven by the animated bone.
	FTransform SocketBaseTransform = FTransform::Identity;
	if (ArmsMesh && GripSocket == TEXT("ik_hand_gun") && ArmsMesh->DoesSocketExist(TEXT("HandGrip_R")))
	{
		const FTransform IkWorld = ArmsMesh->GetSocketTransform(TEXT("ik_hand_gun"));
		const FTransform GripWorld = ArmsMesh->GetSocketTransform(TEXT("HandGrip_R"));
		SocketBaseTransform = GripWorld.GetRelativeTransform(IkWorld);
		UE_LOG(LogRC, Log, TEXT("WeaponViewmodel: ik offset loc=%s rot=%s"),
			*SocketBaseTransform.GetLocation().ToString(),
			*SocketBaseTransform.GetRotation().Rotator().ToString());
	}
	UE_LOG(LogRC, Log, TEXT("WeaponViewmodel: rifle attach=%s"),
		GripSocket != NAME_None ? *GripSocket.ToString() : TEXT("<camera>"));
	// Keep the official first-person-template hierarchy: the FP mesh remains
	// a child of the armed world body; ABP_FP_Copy copies that animated pose.
	ArmsMesh->SetHiddenInGame(false);
	ArmsMesh->SetVisibility(true);
	ArmsMesh->SetOnlyOwnerSee(true);
	ArmsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	// The visible first-person mesh is a dedicated arms-only skinned mesh.
	// Do not hide material sections here: most of Manny's hands/arms are in the
	// torso material section, so section hiding removes the limbs as well.

	ArmsIdleAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS")));
	ArmsJogAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jog/MF_Rifle_Jog_Fwd.MF_Rifle_Jog_Fwd")));
	ArmsFireAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Fire.MM_Rifle_Fire")));
	ArmsReloadAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Reload.MM_Rifle_Reload")));
	ArmsFireMontage = Cast<UAnimMontage>(StaticLoadObject(UAnimMontage::StaticClass(), nullptr,
		TEXT("/Game/Variant_Shooter/Anims/FP_Rifle_Shoot_Montage.FP_Rifle_Shoot_Montage")));
	// Base pose comes from ABP_FP_Copy; direct single-node playback is
	// reserved temporarily for the verified non-additive reload sequence.
	// Third-person body: invisible to the owner but still casts the full
	// armed-body shadow (the poseable clone overlay renders it for others).
	if (ACharacter* Char = Cast<ACharacter>(Owner))
	{
		if (USkeletalMeshComponent* Body = Char->GetMesh())
		{
			// The source body never casts: the player's single shadow comes
			// from the world-space representation (ClonePoseMesh + the held
			// item) in ARCPlayerCharacter. GetMesh() is also hidden, so
			// CastHiddenShadow here would only add a second shadow caster.
			Body->SetOwnerNoSee(true);
			Body->SetCastHiddenShadow(false);
			Body->SetCastShadow(false);
		}
	}
	ArmsVM = ArmsMesh;
	// FP must not cast shadows: the armed-body shadow comes from the
	// clone-path poseable on the third-person mesh instead.
	ArmsMesh->SetCastShadow(false);
	if (UStaticMesh* Mesh = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Game/Weapons/Rifle/Meshes/SM_Rifle_NoMag.SM_Rifle_NoMag"))))
	{
		// Epic's shooter-template rifle already has the correct grip pivot,
		// size, and orientation for the HandGrip_R socket. Do not normalize or
		// auto-rotate it: the previous custom-mesh compensation pointed the
		// barrel backward and pushed the gun outside the camera frame.
		RifleMesh->SetStaticMesh(Mesh);
		RifleScale = 1.0f;
		RestLoc = SocketBaseTransform.GetLocation();
		RestRot = SocketBaseTransform.GetRotation().Rotator();
		MuzzleLocal = FVector(0.0f, 50.9f, 9.9f); // template Muzzle socket position
		BoundsOrigin = FVector::ZeroVector;
	}

	RifleMesh->SetRelativeLocationAndRotation(RestLoc, RestRot);

	// Visible detachable magazine. SM_Rifle is a rigid one-piece mesh, so the
	// magazine geometry was split into its own static mesh with the same pivot.
	// Identity relative transform seats it exactly in the rifle; reload moves it
	// around its own bounds centre below.
	if (UStaticMesh* MagAsset = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Game/Weapons/Rifle/Meshes/SM_Rifle_Magazine.SM_Rifle_Magazine"))))
	{
		MagazineMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("RifleMagazineVM"));
		MagazineMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MagazineMesh->SetCastShadow(false);
		MagazineMesh->SetOnlyOwnerSee(true);
		MagazineMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		MagazineMesh->SetupAttachment(RifleMesh);
		Owner->AddInstanceComponent(MagazineMesh);
		MagazineMesh->RegisterComponent();
		MagazineMesh->SetStaticMesh(MagAsset);
		MagazineMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		MagazineCenterLocal = MagAsset->GetBounds().Origin;
	}
	if (UMaterialInterface* RifleMaterial = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Game/Weapons/Rifle/Materials/M_Rifle.M_Rifle"))))
	{
		RifleMesh->SetMaterial(0, RifleMaterial);
		if (MagazineMesh)
		{
			MagazineMesh->SetMaterial(0, RifleMaterial);
		}
	}

	TrySetupExternalFPSViewmodel(Camera, ArmsMesh);

	// ---- Traveling tracer pool ----
	// Small round-robin pool of emissive streak meshes (engine sphere scaled
	// long and thin). No collision, no shadows, no per-shot allocation.
	// Sustained fire is ~7.7 bursts/sec x 3 rounds = ~23 tracers/sec and each
	// tracer lives < 0.15 s at 350 m/s over 30 m, so 12 slots never starve.
	UStaticMesh* TracerMesh = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	UMaterialInterface* TracerMat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
	UMaterialInstanceDynamic* SharedMID = TracerMat ? UMaterialInstanceDynamic::Create(TracerMat, Owner) : nullptr;
	if (SharedMID)
	{
		SharedMID->SetVectorParameterValue(TEXT("Color"), TracerColor);
		SharedMID->SetVectorParameterValue(TEXT("EmissiveColor"), TracerColor);
		SharedMID->SetScalarParameterValue(TEXT("EmissiveStrength"), TracerEmissiveStrength);
		TracerMID = SharedMID;
	}
	constexpr int32 TracerPoolSize = 12;
	TracerMeshes.Reserve(TracerPoolSize);
	Tracers.SetNum(TracerPoolSize);
	for (int32 I = 0; I < TracerPoolSize; ++I)
	{
		UStaticMeshComponent* T = NewObject<UStaticMeshComponent>(Owner,
			*FString::Printf(TEXT("Tracer_%d"), I));
		T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		T->SetGenerateOverlapEvents(false);
		T->SetCastShadow(false);
		T->SetReceivesDecals(false);
		T->SetMobility(EComponentMobility::Movable);
		T->SetVisibility(false);
		Owner->AddInstanceComponent(T);
		T->RegisterComponent();
		if (TracerMesh) { T->SetStaticMesh(TracerMesh); }
		if (SharedMID) { T->SetMaterial(0, SharedMID); }
		TracerMeshes.Add(T);
	}

	// Muzzle flash light: warm white-yellow, dark at rest, one point light
	// whose intensity is animated on each shot (no spawning, no shadows).
	MuzzleLight = NewObject<UPointLightComponent>(Owner, TEXT("MuzzleLight"));
	MuzzleLight->SetMobility(EComponentMobility::Movable);
	MuzzleLight->SetupAttachment(Camera);
	Owner->AddInstanceComponent(MuzzleLight);
	MuzzleLight->RegisterComponent();
	MuzzleLight->SetLightColor(MuzzleFlashColor);
	MuzzleLight->SetIntensity(0.0f);
	MuzzleLight->SetAttenuationRadius(MuzzleFlashRadiusCm);
	MuzzleLight->SetCastShadows(false);

	// Gun-mounted flashlight. Same runtime creation/attach pattern as
	// MuzzleLight (attached to the camera so the beam always follows the aim
	// direction), but a movable, shadow-casting spot light. It is parked a
	// little ahead of the eye so the cone starts in front of the first-person
	// arms/rifle and cannot self-illuminate them into glare.
	// Order matters: attach + RegisterComponent FIRST, then configure, so the
	// component is live when its properties change (and Mobility is set before
	// registration, which is what the renderer requires for a dynamic light).
	WeaponLight = NewObject<USpotLightComponent>(Owner, TEXT("WeaponFlashlight"));
	WeaponLight->SetMobility(EComponentMobility::Movable);
	WeaponLight->SetupAttachment(Camera);
	Owner->AddInstanceComponent(WeaponLight);
	WeaponLight->RegisterComponent();
	WeaponLight->SetRelativeLocationAndRotation(WeaponLightOffset, FRotator::ZeroRotator);
	WeaponLight->SetAttenuationRadius(WeaponLightRangeM * 100.0f);
	WeaponLight->SetOuterConeAngle(WeaponLightOuterConeDeg);
	WeaponLight->SetInnerConeAngle(FMath::Min(WeaponLightInnerConeDeg, WeaponLightOuterConeDeg));
	WeaponLight->SetIntensity(WeaponLightIntensityCd);
	WeaponLight->SetLightColor(WeaponLightColor);
	WeaponLight->SetCastShadows(true);
	WeaponLight->SetVisibility(false); // OFF at spawn; auto-on at night, F overrides
	WeaponLight->SetIntensity(0.0f);   // idle state: dark until enabled
	bWeaponLightOn = false;
	UE_LOG(LogRC, Log,
		TEXT("WeaponFlashlight: created registered=%d mobility=%d radius=%.0f inner=%.1f outer=%.1f cd=%.0f offset=%s"),
		WeaponLight->IsRegistered() ? 1 : 0, (int32)WeaponLight->Mobility,
		WeaponLight->AttenuationRadius, WeaponLight->InnerConeAngle, WeaponLight->OuterConeAngle,
		WeaponLightIntensityCd, *WeaponLightOffset.ToString());

	// Visible weapon-light body on the rifle viewmodel. Attached to whichever
	// rifle mesh is actually visible: the external FPSPack skeletal rifle, or
	// the static-mesh fallback rifle. Component-space (no bone socket) so the
	// offset is in the rifle's own frame and independent of animation/scale.
	USceneComponent* FlashlightParent = (bUseExternalFPSViewmodel && ExternalRifleMesh)
		? static_cast<USceneComponent*>(ExternalRifleMesh.Get())
		: static_cast<USceneComponent*>(RifleMesh.Get());
	if (FlashlightParent)
	{
		SetupFlashlightMesh(FlashlightParent, NAME_None,
			FlashlightMeshOffset, FlashlightMeshRotation, FlashlightMeshScale);
	}

	// Knife + grenade viewmodels (slots 2 and 3), created once and hidden.
	SetupSlotViewmodels();
	// Slot 1 (rifle) is the start state; the viewmodel setup above already
	// produced the rifle + arms, so just make sure slot visuals match.
	SetActiveSlot(ERCWeaponSlot::Rifle, TEXT("spawn"));

	// Opt-in automated visual verification used by command-line test runs only:
	// after the idle pose settles, make room in the magazine and start the real
	// reload path without requiring keyboard input. Normal game launches are
	// unaffected because the flag must be passed explicitly.
	bViewmodelProbe = FParse::Param(FCommandLine::Get(), TEXT("RCViewmodelProbe"));
	// Opt-in self-screenshot verification: -RCSlotShot=knife|grenade selects the
	// slot ~8 s after BeginPlay and takes a screenshot ~3 s later. Inactive
	// unless the flag is passed explicitly.
	SlotShotName.Reset();
	if (FParse::Value(FCommandLine::Get(), TEXT("RCSlotShot="), SlotShotName))
	{
		if (SlotShotName.Equals(TEXT("knife"), ESearchCase::IgnoreCase))
		{
			SlotShotSlot = ERCWeaponSlot::Knife;
		}
		else if (SlotShotName.Equals(TEXT("grenade"), ESearchCase::IgnoreCase))
		{
			SlotShotSlot = ERCWeaponSlot::Grenade;
		}
		else if (SlotShotName.Equals(TEXT("grenadethrow"), ESearchCase::IgnoreCase))
		{
			// Full throw verification: select slot 3, throw, and take three
			// screenshots (windup / release / explosion) + "Grenade:" logs.
			SlotShotSlot = ERCWeaponSlot::Grenade;
			bSlotShotGrenadeThrow = true;
		}
		else
		{
			SlotShotName.Reset();
		}
		if (!SlotShotName.IsEmpty())
		{
			UE_LOG(LogRC, Log, TEXT("SlotShot: flagged for slot=%s"), *SlotShotName);
		}
	}
}

FVector URCWeaponComponent::ComputeLeftHandGripWorld(bool& bOutValid) const
{
	bOutValid = false;
	if (!ExternalArmsMesh)
	{
		return FVector::ZeroVector;
	}
	auto BonePos = [this](const TCHAR* Name, FVector& Out) -> bool
	{
		if (ExternalArmsMesh->GetBoneIndex(Name) == INDEX_NONE)
		{
			return false;
		}
		Out = ExternalArmsMesh->GetSocketLocation(Name);
		return true;
	};
	FVector Thumb, Finger;
	if (BonePos(TEXT("thumb_02_l"), Thumb))
	{
		if (BonePos(TEXT("middle_02_l"), Finger) || BonePos(TEXT("middle_01_l"), Finger))
		{
			bOutValid = true;
			return (Thumb + Finger) * 0.5f;
		}
	}
	if (BonePos(TEXT("hand_l"), Thumb))
	{
		bOutValid = true;
		return Thumb;
	}
	return FVector::ZeroVector;
}

FVector URCWeaponComponent::ComputeRightHandGripWorld(bool& bOutValid, bool& bOutVisible) const
{
	bOutValid = false;
	bOutVisible = false;
	if (!ExternalArmsMesh)
	{
		return FVector::ZeroVector;
	}
	auto BonePos = [this](const TCHAR* Name, FVector& Out) -> bool
	{
		if (ExternalArmsMesh->GetBoneIndex(Name) == INDEX_NONE)
		{
			return false;
		}
		Out = ExternalArmsMesh->GetSocketLocation(Name);
		return true;
	};
	FVector Thumb, Finger;
	if (BonePos(TEXT("thumb_02_r"), Thumb))
	{
		if (BonePos(TEXT("middle_02_r"), Finger) || BonePos(TEXT("middle_01_r"), Finger))
		{
			bOutValid = true;
			const FVector Grip = (Thumb + Finger) * 0.5f;
			bOutVisible = IsInFirstPersonFrustum(Grip);
			return Grip;
		}
	}
	if (BonePos(TEXT("hand_r"), Thumb))
	{
		bOutValid = true;
		bOutVisible = IsInFirstPersonFrustum(Thumb);
		return Thumb;
	}
	return FVector::ZeroVector;
}

bool URCWeaponComponent::IsInFirstPersonFrustum(const FVector& WorldPos) const
{
	if (!ViewCam)
	{
		return false;
	}
	const FTransform CamXf = ViewCam->GetComponentTransform();
	const FVector CamSpace = CamXf.InverseTransformPosition(WorldPos);
	if (CamSpace.X < 12.0f)
	{
		return false; // behind the eye / inside the near plane
	}
	// 85 deg FP field of view -> a generous vertical/horizontal half-angle box.
	// The base pose puts hand_r at ~(-0.05, +0.02, -0.19) in camera space, i.e.
	// X < 0 (behind the eye): that is why the held item uses the left hand.
	const float HalfH = CamSpace.X * 0.92f; // FOV 85 horizontal
	const float HalfV = CamSpace.X * 0.52f; // FOV 53 vertical
	return FMath::Abs(CamSpace.Y) <= HalfH && FMath::Abs(CamSpace.Z) <= HalfV;
}

void URCWeaponComponent::UpdateThrowArmVisibility()
{
	const bool bClipActive = bExternalThrowAnimActive && ExternalArmsThrowAnim != nullptr;
	if (!bClipActive)
	{
		ThrowProceduralWeight = (GrenadeThrowLeft > 0.0f) ? 1.0f : 0.0f;
		bThrowUsesRightHand = false;
		return;
	}
	bool bValid = false, bVisible = false;
	const FVector RightGrip = ComputeRightHandGripWorld(bValid, bVisible);
	// The authored clip only sells the throw when its right hand actually
	// enters the first-person view. Blending the procedural arm motion in at a
	// small weight keeps the animation readable even with the clip running.
	bThrowUsesRightHand = bValid && bVisible;
	ThrowProceduralWeight = bThrowUsesRightHand ? 0.0f : 1.0f;
	// One diagnostic line per throw activation, never per tick.
	static bool bLoggedThisThrow = false;
	if (bValid && !bLoggedThisThrow)
	{
		bLoggedThisThrow = true;
		const FVector CamSpace = ViewCam
			? ViewCam->GetComponentTransform().InverseTransformPosition(RightGrip)
			: FVector::ZeroVector;
		UE_LOG(LogRC, Display,
			TEXT("Grenade: throw hand (right=hand_r) world=%s camSpace=%s visible=%d -> %s"),
			*RightGrip.ToCompactString(), *CamSpace.ToCompactString(), bVisible ? 1 : 0,
			bThrowUsesRightHand ? TEXT("clip drives the throw (procedural weight 0)")
				: TEXT("right hand off screen: procedural arm motion drives the throw"));
	}
	if (!bExternalThrowAnimActive)
	{
		bLoggedThisThrow = false;
	}
}

void URCWeaponComponent::UpdateHeldSlotViewmodel()
{
	// The authored slot clips (blenderjobs/run_weapon_clips.py) put the weapon
	// in the RIGHT hand inside the 85 deg frustum and author the hand_item_r
	// frame (its +Z is the blade / muzzle axis). So the held item is placed on
	// the live RIGHT-hand grip point and oriented from the animated item bone,
	// exactly like the attach convention (Roll -90 keeps mesh -Y = blade along
	// the bone's +Z). The old left-hand solve remains as the fallback for rigs
	// whose authored clips are missing (then hand_r is still below the view).
	if (!bUseExternalFPSViewmodel || !ExternalArmsMesh || !ViewCam)
	{
		return;
	}
	const FTransform CamXf = ViewCam->GetComponentTransform();
	bool bLeftGripValid = false;
	const FVector LeftGripW = ComputeLeftHandGripWorld(bLeftGripValid);
	bool bRightValid = false, bRightVisible = false;
	const FVector RightGripW = ComputeRightHandGripWorld(bRightValid, bRightVisible);

	// The item bone (hand_item_r) is the animated weapon anchor; the authored
	// clips rotate its frame so +Z is the blade / throw direction.
	const bool bHasItemBone = ExternalArmsMesh->GetBoneIndex(TEXT("hand_item_r")) != INDEX_NONE;
	const FTransform ItemXf = bHasItemBone
		? ExternalArmsMesh->GetSocketTransform(TEXT("hand_item_r"))
		: FTransform::Identity;
	// Authored-frame orientation: identical to the mesh attachment (Roll -90).
	// Fallback (no item bone): the legacy camera-space blade-direction solve.
	const FQuat LegacyQ = CamXf.GetRotation()
		* FRotationMatrix::MakeFromYX(-KnifeHeldBladeDirCam.GetSafeNormal(), KnifeHeldXHintCam).ToQuat();
	const FQuat ItemQ = bHasItemBone
		? ItemXf.GetRotation() * KnifeMeshRotation.Quaternion()
		: LegacyQ;
	// Which hand carries the item this frame? The authored clips (knife idle /
	// slash / stab / draw, grenade idle / throw, weapon shift) bring the right
	// hand into the frustum; only when it is genuinely off screen (missing
	// clips, untouched base pose) do we fall back to the legacy left-hand solve.
	const bool bSlotClipDriving = (bExternalSlotClipActive || bExternalThrowAnimActive
		|| GetSlotIdleClip(ActiveSlot) != nullptr);
	const bool bUseRight = bRightValid && (bRightVisible || bSlotClipDriving);
	const bool bHaveGrip = bUseRight || bLeftGripValid;
	const FVector GripW = bUseRight ? RightGripW : LeftGripW;

	// ---- Knife (slot 2) ----
	if (KnifeMesh && KnifeMesh->IsVisible() && ActiveSlot == ERCWeaponSlot::Knife && bHaveGrip)
	{
		// Authored blade direction from the animated item bone (ItemQ already
		// fell back to the legacy camera-space solve when the bone is absent).
		const FQuat QW = (bUseRight && bHasItemBone) ? ItemQ : LegacyQ;
		FVector GripLocal = KnifeGripNudge;
		if (const UStaticMesh* KM = KnifeMesh->GetStaticMesh())
		{
			const FBoxSphereBounds KB = KM->GetBounds();
			GripLocal = KB.Origin + FVector(0.0f, KnifeHeldGripFraction * KB.BoxExtent.Y, 0.0f);
		}
		const FVector Scale = KnifeMesh->GetComponentScale();
		KnifeMesh->SetWorldLocationAndRotation(GripW - QW.RotateVector(GripLocal * Scale), QW);
		KnifeMesh->SetWorldScale3D(Scale);
	}

	// ---- Grenade (slot 3) ----
	if (GrenadeMesh)
	{
		const bool bThrowing = GrenadeThrowLeft > 0.0f || bExternalThrowAnimActive || bGrenadeThrowPending;
		if (bThrowing)
		{
			// The grenade rides whichever hand is actually doing the throw.
			// UpdateThrowArmVisibility() decided this tick whether the authored
			// clip's hand_r is in view (bThrowUsesRightHand); the modelled clip
			// keeps it there for the whole throw, so the procedural fallback is
			// only used with the old/missing clip.
			if (bThrowUsesRightHand && bRightValid && bRightVisible)
			{
				const FQuat QW = bHasItemBone
					? ItemQ : (CamXf.GetRotation() * FRotator(20.0f, 0.0f, 0.0f).Quaternion());
				FVector Centre = FVector::ZeroVector;
				if (const UStaticMesh* GM = GrenadeMesh->GetStaticMesh())
				{
					Centre = GM->GetBounds().Origin;
				}
				const FVector Scale = GrenadeMesh->GetComponentScale();
				GrenadeMesh->SetWorldLocationAndRotation(
					RightGripW - QW.RotateVector(Centre * Scale), QW);
				GrenadeMesh->SetWorldScale3D(Scale);
			}
			else if (bLeftGripValid && GrenadeMesh->IsVisible())
			{
				// Procedural path: the grenade stays locked to the visible left
				// hand, which the throw motion swings up and forward.
				const FQuat QW = CamXf.GetRotation() * FRotator(20.0f, 0.0f, 0.0f).Quaternion();
				FVector Centre = FVector::ZeroVector;
				if (const UStaticMesh* GM = GrenadeMesh->GetStaticMesh())
				{
					Centre = GM->GetBounds().Origin;
				}
				const FVector Scale = GrenadeMesh->GetComponentScale();
				GrenadeMesh->SetWorldLocationAndRotation(LeftGripW - QW.RotateVector(Centre * Scale), QW);
				GrenadeMesh->SetWorldScale3D(Scale);
			}
		}
		else if (GrenadeMesh->IsVisible() && ActiveSlot == ERCWeaponSlot::Grenade && bHaveGrip)
		{
			// Idle hold: authored grenade-hold clip frame (right hand, in view).
			const FQuat QW = (bUseRight && bHasItemBone)
				? ItemQ
				: (CamXf.GetRotation() * FRotator(20.0f, 0.0f, 0.0f).Quaternion());
			FVector Centre = FVector::ZeroVector;
			if (const UStaticMesh* GM = GrenadeMesh->GetStaticMesh())
			{
				Centre = GM->GetBounds().Origin;
			}
			const FVector Scale = GrenadeMesh->GetComponentScale();
			GrenadeMesh->SetWorldLocationAndRotation(GripW - QW.RotateVector(Centre * Scale), QW);
			GrenadeMesh->SetWorldScale3D(Scale);
		}
	}
}

void URCWeaponComponent::UpdateSlotShotProbe(float DeltaTime)
{
	if (SlotShotName.IsEmpty() || bSlotShotRequested)
	{
		return;
	}
	// Player only.
	if (!Cast<ARCPlayerCharacter>(GetOwner()))
	{
		return;
	}
	SlotShotTime += DeltaTime;
	if (!bSlotShotSelected)
	{
		if (SlotShotTime >= 8.0f)
		{
			bSlotShotSelected = true;
			SlotShotLogTime = SlotShotTime;
			SetActiveSlot(SlotShotSlot, TEXT("RCSlotShot"));
		}
		return;
	}

	// ---- -RCSlotShot=grenadethrow: full throw verification ----
	// Selects slot 3, throws, and takes three screenshots: RCThrow_1 at the
	// windup, RCThrow_2 at the release frame, RCThrow_3 once the explosion is
	// up. Every beat logs "Grenade:" hand / projectile positions so the picture
	// can be verified numerically as well as visually.
	if (bSlotShotGrenadeThrow)
	{
		if (!bSlotShotThrown)
		{
			if (GrenadeCount <= 0)
			{
				// Guarantee a grenade for the probe (no gameplay asset needed).
				GrenadeCount = 1;
			}
			if (SlotShotTime - SlotShotLogTime >= 1.2f)
			{
				bSlotShotThrown = true;
				SlotShotThrowClock = 0.0f;
				if (ActiveSlot != ERCWeaponSlot::Grenade)
				{
					SetActiveSlot(ERCWeaponSlot::Grenade, TEXT("RCSlotShot:grenadethrow"));
				}
				if (ThrowGrenade())
				{
					SlotShotThrowReleaseAt = PendingGrenadeReleaseAt > 0.0f
						? PendingGrenadeReleaseAt : GrenadeThrowTotal * 0.5f;
					SlotShotThrowStage = 0;
					UE_LOG(LogRC, Display,
						TEXT("SlotShot: grenadethrow start - throwTotal=%.2fs release@%.2fs fuse=%.2fs"),
						GrenadeThrowTotal, SlotShotThrowReleaseAt, GrenadeFuseSeconds);
				}
			}
			return;
		}
		SlotShotThrowClock += DeltaTime;
		const float Clock = SlotShotThrowClock;
		const float ReleaseAt = FMath::Max(0.05f, SlotShotThrowReleaseAt);
		auto LogHands = [this](const TCHAR* Beat)
		{
			bool bLeftValid = false, bRightValid = false, bRightVisible = false;
			const FVector Left = ComputeLeftHandGripWorld(bLeftValid);
			const FVector Right = ComputeRightHandGripWorld(bRightValid, bRightVisible);
			const FVector CamLoc = ViewCam ? ViewCam->GetComponentLocation() : FVector::ZeroVector;
			const FQuat CamQ = ViewCam ? ViewCam->GetComponentTransform().GetRotation() : FQuat::Identity;
			const FVector GW = GrenadeMesh ? GrenadeMesh->GetComponentLocation() : FVector::ZeroVector;
			UE_LOG(LogRC, Display,
				TEXT("Grenade: beat=%s heldGrenade=%s (camSpace=%s) leftHand=%s(v=%d) "
					"rightHand=%s(v=%d,onScreen=%d) throwWeight=%.2f rightHandThrows=%d"),
				Beat, *GW.ToCompactString(), *CamQ.UnrotateVector(GW - CamLoc).ToCompactString(),
				*Left.ToCompactString(), bLeftValid ? 1 : 0,
				*Right.ToCompactString(), bRightValid ? 1 : 0, bRightVisible ? 1 : 0,
				ThrowProceduralWeight, bThrowUsesRightHand ? 1 : 0);
		};
		if (SlotShotThrowStage == 0 && Clock >= FMath::Max(0.10f, ReleaseAt * 0.75f))
		{
			SlotShotThrowStage = 1;
			FScreenshotRequest::RequestScreenshot(TEXT("RCThrow_1"), false, false);
			LogHands(TEXT("windup"));
		}
		else if (SlotShotThrowStage == 1 && Clock >= ReleaseAt + 0.06f)
		{
			SlotShotThrowStage = 2;
			FScreenshotRequest::RequestScreenshot(TEXT("RCThrow_2"), false, false);
			LogHands(TEXT("release"));
		}
		else if (SlotShotThrowStage == 2 && Clock >= ReleaseAt + FMath::Max(0.2f, GrenadeFuseSeconds) + 0.15f)
		{
			SlotShotThrowStage = 3;
			FScreenshotRequest::RequestScreenshot(TEXT("RCThrow_3"), false, false);
			LogHands(TEXT("explosion"));
			bSlotShotRequested = true;
			UE_LOG(LogRC, Display,
				TEXT("SlotShot: RCThrow_1..3 written (windup/release/explosion) at clock=%.2fs"), Clock);
		}
		return;
	}

	if (!bSlotShotLogged && SlotShotTime - SlotShotLogTime >= 3.0f)
	{
		bSlotShotLogged = true;
		bSlotShotRequested = true;
		const FString FileName = FString::Printf(TEXT("RCSlot_%s"), *SlotShotName);
		FScreenshotRequest::RequestScreenshot(FileName, false, false);
		const FVector CamLoc = ViewCam ? ViewCam->GetComponentLocation() : FVector::ZeroVector;
		const FQuat CamQ = ViewCam ? ViewCam->GetComponentTransform().GetRotation() : FQuat::Identity;
		const FVector KWorld = KnifeMesh ? KnifeMesh->GetComponentLocation() : FVector::ZeroVector;
		const FVector KCam = CamQ.UnrotateVector(KWorld - CamLoc);
		UE_LOG(LogRC, Display,
			TEXT("SlotShot: screenshot=%s knifeCamSpace=%s knifeWorld=%s camDist=%.1f"),
			*FileName, *KCam.ToString(), *KWorld.ToString(),
			FVector::Dist(KWorld, CamLoc));
	}
}

bool URCWeaponComponent::TrySetupExternalFPSViewmodel(UCameraComponent* Camera,
	USkeletalMeshComponent* MannyArmsMesh)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Camera)
	{
		return false;
	}

	USkeletalMesh* ArmsAsset = Cast<USkeletalMesh>(StaticLoadObject(USkeletalMesh::StaticClass(), nullptr,
		TEXT("/Game/RuinedCity/Weapons/FPSPack/FP_Arms.FP_Arms")));
	USkeletalMesh* RifleAsset = Cast<USkeletalMesh>(StaticLoadObject(USkeletalMesh::StaticClass(), nullptr,
		TEXT("/Game/RuinedCity/Weapons/FPSPack/Rifle_01.Rifle_01")));
	if (!ArmsAsset || !RifleAsset)
	{
		UE_LOG(LogRC, Warning, TEXT("WeaponViewmodel: external FPS pack assets are not imported; using fallback viewmodel"));
		return false;
	}

	auto LoadAnim = [](const TCHAR* Path) -> UAnimationAsset*
	{
		return Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr, Path));
	};
	ExternalArmsBaseAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_Rifle_01_BasePose.FP_Arms_Rifle_01_BasePose"));
	ExternalArmsWalkAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_Rifle_01_Walk.FP_Arms_Rifle_01_Walk"));
	ExternalArmsRunAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_Rifle_01_Run.FP_Arms_Rifle_01_Run"));
	ExternalArmsFireAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_Rifle_01_Fire.FP_Arms_Rifle_01_Fire"));
	ExternalArmsReloadAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_Rifle_01_Reload.FP_Arms_Rifle_01_Reload"));
	// Authored weapon-hand clips (Content/Python/import_fpspack_weapon_clips.py).
	// The improved throw (pin-pull beat + in-frustum overhand) replaces the old
	// FP_Arms_GrenadeThrow when present; the old clip stays as the fallback.
	ExternalArmsThrowAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_GrenadeThrow2.FP_Arms_GrenadeThrow2"));
	if (!ExternalArmsThrowAnim)
	{
		ExternalArmsThrowAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_GrenadeThrow.FP_Arms_GrenadeThrow"));
	}
	ExternalArmsKnifeIdleAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_KnifeIdle.FP_Arms_KnifeIdle"));
	ExternalArmsKnifeSlashAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_KnifeSlash.FP_Arms_KnifeSlash"));
	ExternalArmsKnifeStabAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_KnifeStab.FP_Arms_KnifeStab"));
	ExternalArmsKnifeDrawAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_KnifeDraw.FP_Arms_KnifeDraw"));
	ExternalArmsGrenadeHoldAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_GrenadeHold.FP_Arms_GrenadeHold"));
	ExternalArmsWeaponShiftAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_WeaponShift.FP_Arms_WeaponShift"));
	{
		auto ClipLen = [](UAnimationAsset* A)
		{
			return Cast<UAnimSequence>(A) ? Cast<UAnimSequence>(A)->GetPlayLength() : 0.0f;
		};
		UE_LOG(LogRC, Log,
			TEXT("WeaponViewmodel: FPSPack slot clips knifeIdle=%.2fs slash=%.2fs stab=%.2fs draw=%.2fs "
				"grenadeHold=%.2fs shift=%.2fs"),
			ClipLen(ExternalArmsKnifeIdleAnim), ClipLen(ExternalArmsKnifeSlashAnim),
			ClipLen(ExternalArmsKnifeStabAnim), ClipLen(ExternalArmsKnifeDrawAnim),
			ClipLen(ExternalArmsGrenadeHoldAnim), ClipLen(ExternalArmsWeaponShiftAnim));
		if (!ExternalArmsKnifeIdleAnim || !ExternalArmsKnifeSlashAnim || !ExternalArmsKnifeStabAnim
			|| !ExternalArmsGrenadeHoldAnim)
		{
			UE_LOG(LogRC, Warning,
				TEXT("WeaponViewmodel: authored knife/grenade hand clips missing (import_fpspack_weapon_clips.py) - "
					"knife keeps the procedural swing, grenade keeps the old clip"));
		}
	}
	if (ExternalArmsThrowAnim)
	{
		const float ThrowLen = Cast<UAnimSequence>(ExternalArmsThrowAnim) ? Cast<UAnimSequence>(ExternalArmsThrowAnim)->GetPlayLength() : 0.0f;
		UE_LOG(LogRC, Log, TEXT("WeaponViewmodel: FPSPack grenade throw clip=%s length=%.3fs"),
			*ExternalArmsThrowAnim->GetName(), ThrowLen);
	}
	else
	{
		UE_LOG(LogRC, Warning, TEXT("WeaponViewmodel: FPSPack grenade throw clip missing (FP_Arms_GrenadeThrow); grenade keeps the procedural wiggle"));
	}
	ExternalRifleBaseAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/Rifle_01_BasePose.Rifle_01_BasePose"));
	ExternalRifleFireAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/Rifle_01_Fire.Rifle_01_Fire"));
	ExternalRifleReloadAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/Rifle_01_Reload.Rifle_01_Reload"));
	if (!ExternalArmsBaseAnim || !ExternalArmsFireAnim || !ExternalArmsReloadAnim ||
		!ExternalRifleBaseAnim || !ExternalRifleFireAnim || !ExternalRifleReloadAnim)
	{
		UE_LOG(LogRC, Warning, TEXT("WeaponViewmodel: external FPS pack animations are incomplete; using fallback viewmodel"));
		return false;
	}
	// The full Kuptchi pack includes a 4.96 s breathing cycle. Use it as the
	// idle layer instead of the one-frame BasePose so the hands/rifle stay alive.
	if (UAnimationAsset* BreathingAnim = LoadAnim(TEXT("/Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_Rifle_01_Breathing.FP_Arms_Rifle_01_Breathing")))
	{
		ExternalArmsBaseAnim = BreathingAnim;
	}

	ExternalArmsBaseLoc = FVector::ZeroVector;
	ExternalArmsBaseRot = FRotator::ZeroRotator;

	ExternalArmsMesh = NewObject<USkeletalMeshComponent>(Owner, TEXT("FPSPackArms"));
	ExternalArmsMesh->SetSkeletalMesh(ArmsAsset);
	ExternalArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExternalArmsMesh->SetCastShadow(false);
	ExternalArmsMesh->SetOnlyOwnerSee(true);
	ExternalArmsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	ExternalArmsMesh->SetupAttachment(Camera);
	ExternalArmsMesh->SetRelativeLocationAndRotation(ExternalArmsBaseLoc, ExternalArmsBaseRot);
	ExternalArmsMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Owner->AddInstanceComponent(ExternalArmsMesh);
	ExternalArmsMesh->RegisterComponent();

	ExternalRifleMesh = NewObject<USkeletalMeshComponent>(Owner, TEXT("FPSPackRifle"));
	ExternalRifleMesh->SetSkeletalMesh(RifleAsset);
	ExternalRifleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExternalRifleMesh->SetCastShadow(false);
	ExternalRifleMesh->SetOnlyOwnerSee(true);
	ExternalRifleMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	const bool bHasItemBone = ExternalArmsMesh->GetBoneIndex(TEXT("hand_item_r")) != INDEX_NONE;
	ExternalRifleMesh->SetupAttachment(ExternalArmsMesh, bHasItemBone ? FName(TEXT("hand_item_r")) : NAME_None);
	// The authored Blender scene keeps Rifle_01_Armature parented to
	// hand_item_r with a constant 90 degree X offset and zero translation.
	// UE positive roll uses the opposite quaternion sign from Blender's X
	// rotation, so the correct attachment value is -90 here. This reproduces
	// the authored magazine/hand offsets through the complete reload clip;
	// using only the inverse base roll (-85.146 deg) leaves a ~5 degree error.
	const FRotator RifleToItemRotation(0.0f, 0.0f, -90.0f);
	ExternalRifleMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, RifleToItemRotation);
	ExternalRifleMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Owner->AddInstanceComponent(ExternalRifleMesh);
	ExternalRifleMesh->RegisterComponent();

	// Runtime material overrides make the custom pack textures independent of
	// mesh-slot editor serialization. The tactical arms material replaces the
	// accidental plain-white FBX material; the rifle uses Kuptchi's official
	// dark Rifle_01_Albedo rather than the embedded detailed test texture.
	if (UMaterialInterface* ArmsMaterial = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Game/RuinedCity/Weapons/FPSPack/M_FPSArms_Tactical.M_FPSArms_Tactical"))))
	{
		ExternalArmsMesh->SetMaterial(0, ArmsMaterial);
	}
	if (UMaterialInterface* RifleMaterial = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Game/RuinedCity/Weapons/FPSPack/M_Rifle_01_Pack.M_Rifle_01_Pack"))))
	{
		ExternalRifleMesh->SetMaterial(0, RifleMaterial);
	}

	// The old Manny overlay stays registered for gameplay compatibility, but it
	// is fully hidden. The visible world body continues to provide shadows.
	if (MannyArmsMesh)
	{
		MannyArmsMesh->SetVisibility(false);
		MannyArmsMesh->SetHiddenInGame(true);
	}
	if (RifleMesh)
	{
		RifleMesh->SetVisibility(false);
		RifleMesh->SetHiddenInGame(true);
	}
	if (MagazineMesh)
	{
		MagazineMesh->SetVisibility(false);
		MagazineMesh->SetHiddenInGame(true);
	}

	ExternalArmsMesh->SetPlayRate(1.0f);
	ExternalRifleMesh->SetPlayRate(1.0f);
	ExternalArmsMesh->PlayAnimation(ExternalArmsBaseAnim, true);
	ExternalRifleMesh->PlayAnimation(ExternalRifleBaseAnim, true);
	CurrentExternalArmsLoop = ExternalArmsBaseAnim;
	CurrentExternalRifleAnim = ExternalRifleBaseAnim;
	bUseExternalFPSViewmodel = true;
	UE_LOG(LogRC, Log, TEXT("WeaponViewmodel: FPSPack active arms=%s rifle=%s hand_item_r=%d"),
		*ArmsAsset->GetName(), *RifleAsset->GetName(), bHasItemBone ? 1 : 0);
	return true;
}

void URCWeaponComponent::QueueWorldBodyAction(int32 Kind, float Duration)
{
	// The world body (ARCPlayerCharacter::ClonePoseMesh, the single
	// WorldSpaceRepresentation shadow caster) plays the matching clip for the
	// active slot's action. Duration is the FP action length so the body clip
	// finishes with the viewmodel.
	if (Duration <= 0.0f)
	{
		return;
	}
	WorldBodyActionKind = Kind;
	WorldBodyActionDuration = Duration;
	++WorldBodyActionSerial;
}

void URCWeaponComponent::PlayExternalLocomotionLoop(UAnimationAsset* Anim)
{
	if (!ExternalArmsMesh || !Anim || CurrentExternalArmsLoop == Anim)
	{
		return;
	}
	ExternalArmsMesh->SetPlayRate(1.0f);
	ExternalArmsMesh->PlayAnimation(Anim, true);
	CurrentExternalArmsLoop = Anim;
}

UAnimationAsset* URCWeaponComponent::GetSlotIdleClip(ERCWeaponSlot Slot) const
{
	switch (Slot)
	{
	case ERCWeaponSlot::Knife:
		return ExternalArmsKnifeIdleAnim ? ExternalArmsKnifeIdleAnim.Get() : nullptr;
	case ERCWeaponSlot::Grenade:
		return ExternalArmsGrenadeHoldAnim ? ExternalArmsGrenadeHoldAnim.Get() : nullptr;
	default:
		return nullptr;
	}
}

float URCWeaponComponent::PlaySlotClip(UAnimationAsset* Anim, float Rate, ERCWeaponSlot Slot)
{
	// Plays an authored one-shot arm clip and holds the pose for its length.
	// Returns the gameplay duration (s) so the caller can time the hit.
	if (!ExternalArmsMesh || !Anim)
	{
		return 0.0f;
	}
	float Len = 0.0f;
	if (const UAnimSequence* Seq = Cast<UAnimSequence>(Anim))
	{
		Len = Seq->GetPlayLength();
	}
	if (Len <= 0.05f)
	{
		return 0.0f;
	}
	const float SafeRate = FMath::Max(0.25f, Rate);
	const float Dur = FMath::Max(0.05f, Len / SafeRate);
	ExternalArmsMesh->SetPlayRate(SafeRate);
	ExternalArmsMesh->PlayAnimation(Anim, false);
	ExternalArmsMesh->SetPosition(0.0f, false);
	CurrentExternalArmsLoop = nullptr;
	SlotClipLeft = Dur;
	SlotClipTotal = Dur;
	SlotClipSlot = Slot;
	bExternalSlotClipActive = true;
	return Dur;
}

void URCWeaponComponent::UpdateSlotClip(float DeltaTime)
{
	if (SlotClipLeft > 0.0f)
	{
		SlotClipLeft = FMath::Max(0.0f, SlotClipLeft - DeltaTime);
	}
	// Knife damage lands at the authored contact frame (slash 0.43, stab 0.50).
	if (bExternalSlotClipActive && bSlotClipIsKnifeAction && !bSlotClipHitApplied
		&& SlotClipTotal > 0.05f)
	{
		const float Elapsed = SlotClipTotal - SlotClipLeft;
		if (Elapsed >= SlotClipTotal * FMath::Clamp(SlotClipHitFraction, 0.0f, 1.0f))
		{
			bSlotClipHitApplied = true;
			ApplyMeleeDamage();
		}
	}
	if (bExternalSlotClipActive && SlotClipLeft <= 0.0f)
	{
		bExternalSlotClipActive = false;
		bSlotClipIsKnifeAction = false;
		bWeaponShiftActive = false;
		if (ExternalArmsMesh)
		{
			ExternalArmsMesh->SetPlayRate(1.0f);
		}
		CurrentExternalArmsLoop = nullptr;
	}
}

void URCWeaponComponent::UpdateExternalFPSViewmodel(float DeltaTime, float Speed, bool bSprinting)
{
	if (!bUseExternalFPSViewmodel || !ExternalArmsMesh || !ExternalRifleMesh)
	{
		return;
	}
	// Rifle viewmodel visibility also follows the active slot: the knife and
	// grenade slots keep the arms but hide the rifle.
	const bool bVisible = (AimAlpha < 0.6f) && ActiveSlot == ERCWeaponSlot::Rifle;
	ExternalArmsMesh->SetVisibility(AimAlpha < 0.6f);
	ExternalRifleMesh->SetVisibility(bVisible);

	// Shared root motion keeps hands and rifle locked together. The authored
	// clips provide the large-scale movement; recoil remains a small additive
	// camera-space impulse so hit feedback survives animation blending.
	FVector MotionLoc = FVector::ZeroVector;
	FRotator MotionRot = FRotator::ZeroRotator;
	// Procedural knife wiggle ONLY when no authored knife clip owns the arms.
	// With the authored KnifeSlash / KnifeStab clips the whole motion (arm
	// sweep, wrist roll, torso-ish dip) is baked into the clip; adding the
	// procedural yaw on top would swing the hand out of the frustum.
	if (SwingLeft > 0.0f && !bSlotClipIsKnifeAction)
	{
		const float P = 1.0f - SwingLeft / FMath::Max(0.05f, KnifeSwingTime);
		const float Arc = P < 0.4f ? P / 0.4f : 1.0f - (P - 0.4f) / 0.6f;
		const float Sweep = P < 0.4f ? 55.0f
			: FMath::Lerp(55.0f, -45.0f, (P - 0.4f) / 0.6f);
		MotionRot.Yaw += Sweep;
		MotionRot.Pitch -= Arc * 14.0f;
		MotionLoc.X += Arc * 4.0f;
	}
	// Grenade throw motion: windup (hand drops back and down), pin beat, overhand
	// whip forward/up, then settle. Applied to the whole arms rig so the grenade
	// in hand travels with it. Purely procedural (same approach as the knife
	// swing), weighted by ThrowProceduralWeight: 1 when the authored
	// FP_Arms_GrenadeThrow clip never brings the throwing hand on screen, 0 when
	// it does (then the clip owns the pose and adding the wiggle would double
	// the motion). Zero cost when no throw is running.
	if (GrenadeThrowLeft > 0.0f && ThrowProceduralWeight > 0.0f)
	{
		const float Total = FMath::Max(0.05f, GrenadeThrowTotal > 0.0f ? GrenadeThrowTotal : GrenadeThrowAnimTime);
		const float T = FMath::Clamp(1.0f - GrenadeThrowLeft / Total, 0.0f, 1.0f);
		// 0.00..0.38 wind-up: arm draws back/right and down, elbow cocks.
		// 0.38..0.55 overhand whip: arm snaps forward and up past the eye line.
		// 0.55..1.00 follow-through: arm settles back down to the rest stance.
		float Windup = 0.0f, Whip = 0.0f;
		if (T < 0.38f)
		{
			Windup = FMath::Sin((T / 0.38f) * PI * 0.5f);
		}
		else if (T < 0.55f)
		{
			const float W = (T - 0.38f) / 0.17f;
			Windup = 1.0f - W;
			Whip = FMath::Sin(W * PI * 0.5f);
		}
		else
		{
			const float S = (T - 0.55f) / 0.45f;
			Whip = FMath::Pow(1.0f - FMath::Clamp(S, 0.0f, 1.0f), 1.6f);
		}
		const float W8 = ThrowProceduralWeight;
		MotionLoc += FVector(-11.0f * Windup + 17.0f * Whip, -4.0f * Windup + 3.0f * Whip,
			-6.0f * Windup + 9.0f * Whip) * W8;
		MotionRot.Pitch += (16.0f * Windup - 22.0f * Whip) * W8;
		MotionRot.Yaw += (-9.0f * Windup + 7.0f * Whip) * W8;
		MotionRot.Roll += (10.0f * Windup - 6.0f * Whip) * W8;
	}
	ExternalArmsMesh->SetRelativeLocation(ExternalArmsBaseLoc + MotionLoc + Recoil * 0.25f);
	ExternalArmsMesh->SetRelativeRotation(ExternalArmsBaseRot + MotionRot + RecoilRot * 0.25f);

	// The rifle's moving parts always return to their looping base animation
	// outside one-shot fire/reload playback.
	if (!bReloading && !IsFireAnimActive() && CurrentExternalRifleAnim != ExternalRifleBaseAnim)
	{
		ExternalRifleMesh->SetPlayRate(1.0f);
		ExternalRifleMesh->PlayAnimation(ExternalRifleBaseAnim, true);
		CurrentExternalRifleAnim = ExternalRifleBaseAnim;
	}

	if (bReloading || IsFireAnimActive() || bExternalThrowAnimActive)
	{
		return;
	}
	// ---- Authored slot clips own the arms pose ----------------------------
	// One-shot slot clips (knife slash/stab/draw, weapon shift) are played by
	// the slot state machine; while one runs the locomotion loop must not
	// take the arms back.
	if (bExternalSlotClipActive)
	{
		return;
	}
	// Knife / grenade idle loops: the authored clips keep the held item in the
	// RIGHT hand inside the frustum (standing, walking or running). They are
	// preferred over the rifle locomotion clips because those hold the rifle
	// with a hand layout that leaves the knife/grenade hand off screen.
	if (UAnimationAsset* SlotIdle = GetSlotIdleClip(ActiveSlot))
	{
		if (CurrentExternalArmsLoop != SlotIdle)
		{
			ExternalArmsMesh->SetPlayRate(FMath::Max(0.25f, WeaponIdleClipRate));
			ExternalArmsMesh->PlayAnimation(SlotIdle, true);
			CurrentExternalArmsLoop = SlotIdle;
		}
		return;
	}
	UAnimationAsset* Desired = ExternalArmsBaseAnim;
	if (bSprinting || Speed > 430.0f)
	{
		Desired = ExternalArmsRunAnim ? ExternalArmsRunAnim.Get() : ExternalArmsBaseAnim.Get();
	}
	else if (Speed > 25.0f)
	{
		Desired = ExternalArmsWalkAnim ? ExternalArmsWalkAnim.Get() : ExternalArmsBaseAnim.Get();
	}
	PlayExternalLocomotionLoop(Desired);
}

FVector URCWeaponComponent::GetVisualMuzzleLocation(const FVector& Fallback) const
{
	if (bUseExternalFPSViewmodel && ExternalRifleMesh)
	{
		if (ExternalRifleMesh->GetBoneIndex(TEXT("FrontSight")) != INDEX_NONE)
		{
			const FVector Sight = ExternalRifleMesh->GetSocketLocation(TEXT("FrontSight"));
			return Sight + (ViewCam ? ViewCam->GetForwardVector() * 10.0f : FVector::ZeroVector);
		}
		return ExternalRifleMesh->GetComponentLocation()
			+ (ViewCam ? ViewCam->GetForwardVector() * 45.0f : FVector::ZeroVector);
	}
	return Fallback;
}

void URCWeaponComponent::TryFire()
{
	if (bReloading)
	{
		return;
	}
	// ---- Slot-driven trigger ----
	if (ActiveSlot == ERCWeaponSlot::Knife)
	{
		TryMeleeSwing();
		return;
	}
	if (ActiveSlot == ERCWeaponSlot::Grenade)
	{
		if (GrenadeThrowLeft > 0.0f)
		{
			return; // one throw at a time
		}
		if (GrenadeCount <= 0)
		{
			SetActiveSlot((RoundsInMag <= 0 && ReserveRounds <= 0) ? ERCWeaponSlot::Knife : ERCWeaponSlot::Rifle,
				TEXT("auto:no-grenades"));
			return;
		}
		ThrowGrenade();
		return;
	}
	// Rifle:
	if (FireCooldown > 0.0f)
	{
		return;
	}
	if (RoundsInMag <= 0)
	{
		if (ReserveRounds > 0)
		{
			TryReload();
		}
		else
		{
			// Bone dry: hammer click + "empty" line, then auto-switch to knife.
			if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
			{
				Audio->Play2D(FName(TEXT("sfx_dry")), 1.0f, 0.04f);
				Audio->Play2D(FName(TEXT("vo_empty")), 1.0f, 0.02f);
			}
			SetActiveSlot(ERCWeaponSlot::Knife, TEXT("auto:rifle-dry"));
		}
		return;
	}
	const int32 Burst = FMath::Min(RoundsPerBurst, RoundsInMag);
	RoundsInMag -= Burst;
	FireCooldown = FireInterval;
	ExecuteShot(Burst);
	PlayFireAnim();
	// ExecuteShot spawns the burst's gunshot one-shot itself, so every real
	// burst is audible regardless of ammo state.
	// Occasional fire line: the bank's own cooldown + chance roll gate it.
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		Audio->Play2D(FName(TEXT("vo_fire")), 1.0f, 0.03f);
	}
}

void URCWeaponComponent::PlayShotSound()
{
	USoundBase* Sound = nullptr;
	if (ShotVariants.Num() > 0)
	{
		// Round-robin so consecutive bursts never repeat the same sample.
		const int32 Index = NextShotVariant % ShotVariants.Num();
		NextShotVariant = (Index + 1) % ShotVariants.Num();
		Sound = ShotVariants[Index];
	}
	else
	{
		Sound = ShotFallback;
	}
	if (Sound == nullptr)
	{
		return;
	}
	// One independent one-shot per executed burst (auto-destroy is correct
	// here). +/-6% pitch jitter keeps the repeated shot from sounding stamped.
	const float Pitch = FMath::FRandRange(0.94f, 1.06f);
	UGameplayStatics::SpawnSound2D(GetWorld(), Sound, 0.9f, Pitch);
}

bool URCWeaponComponent::IsFireAnimActive() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < FireAnimUntil;
}

// Additive clips (an AnimSequence whose AdditiveAnimType != None) evaluate a
// DELTA over a base pose — playing one standalone produces the arms-out
// garbage pose. Gate every direct PlayAnimation through this check.
static bool PlayFullBodyClip(USkeletalMeshComponent* Mesh, UAnimationAsset* Anim,
	bool bLoop)
{
	if (!Mesh || !Anim)
	{
		return false;
	}
	if (const UAnimSequence* Seq = Cast<UAnimSequence>(Anim))
	{
		if (Seq->IsValidAdditive())
		{
			UE_LOG(LogRC, Warning,
				TEXT("WeaponAnim: %s is ADDITIVE - skipped standalone playback on %s"),
				*Anim->GetName(), *Mesh->GetName());
			return false;
		}
	}
	Mesh->PlayAnimation(Anim, bLoop);
	return true;
}

void URCWeaponComponent::PlayFireAnim()
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (bUseExternalFPSViewmodel && ExternalArmsMesh && ExternalRifleMesh)
	{
		constexpr float FirePlayRate = 1.8f;
		float FireLength = 0.35f;
		if (const UAnimSequence* Seq = Cast<UAnimSequence>(ExternalArmsFireAnim))
		{
			FireLength = Seq->GetPlayLength();
		}
		FireAnimUntil = Now + FMath::Max(0.12f, FireLength / FirePlayRate);
		ExternalArmsMesh->SetPlayRate(FirePlayRate);
		ExternalRifleMesh->SetPlayRate(FirePlayRate);
		ExternalArmsMesh->PlayAnimation(ExternalArmsFireAnim, false);
		ExternalRifleMesh->PlayAnimation(ExternalRifleFireAnim, false);
		CurrentExternalArmsLoop = nullptr;
		CurrentExternalRifleAnim = ExternalRifleFireAnim;
		return;
	}
	// Auto-fire re-triggers only after the window closes; the recoil kick at
	// the clip's head repeats per burst. Window caps the clip's tail so the
	// idle/jog loop returns quickly.
	FireAnimUntil = Now + 0.35f;
	// The FP mesh copies the body pose through ABP_FP_Copy. Never switch it
	// to single-asset playback, especially not with the additive fire clip.
	// Correct first-person path: Epic's shooter-template FP anim blueprint owns
	// an "Arms" montage slot, and FP_Rifle_Shoot_Montage applies the additive
	// fire delta there. Never play the additive sequence standalone.
	if (ArmsVM && ArmsFireMontage)
	{
		if (UAnimInstance* Anim = ArmsVM->GetAnimInstance())
		{
			Anim->Montage_Play(ArmsFireMontage, 1.0f);
		}
	}
}

void URCWeaponComponent::TryReload()
{
	if (bReloading || RoundsInMag >= MagazineSize || ReserveRounds <= 0)
	{
		return;
	}
	bReloading = true;
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		Audio->Play2D(FName(TEXT("sfx_reload")), 1.0f, 0.03f);
		Audio->Play2D(FName(TEXT("vo_reload")), 1.0f, 0.02f);
	}
	float AuthoredReloadLength = 0.0f;
	if (const UAnimSequence* ReloadSeq = Cast<UAnimSequence>(ArmsReloadAnim))
	{
		AuthoredReloadLength = ReloadSeq->GetPlayLength();
	}
	if (bUseExternalFPSViewmodel && ExternalArmsMesh && ExternalRifleMesh)
	{
		float ArmsLength = 0.0f;
		float RifleLength = 0.0f;
		if (const UAnimSequence* Seq = Cast<UAnimSequence>(ExternalArmsReloadAnim))
		{
			ArmsLength = Seq->GetPlayLength();
		}
		if (const UAnimSequence* Seq = Cast<UAnimSequence>(ExternalRifleReloadAnim))
		{
			RifleLength = Seq->GetPlayLength();
		}
		const float ClipLength = FMath::Max(ArmsLength, RifleLength);
		// The Blender source synchronizes these clips on the same timeline even
		// though the rifle has a 3-frame longer tail (3.292 s vs 3.417 s). Do not
		// normalize them to finish together: that time-warps the magazine away
		// from the left hand. Use one shared rate and let the rifle tail settle.
		constexpr float ReloadRateScale = 1.5f;
		ReloadTotal = ClipLength > 0.05f ? ClipLength / ReloadRateScale : FMath::Max(0.05f, ReloadTime);
		ReloadLeft = ReloadTotal;
		const float ArmsPlayRate = ReloadRateScale;
		const float RiflePlayRate = ReloadRateScale;
		ExternalReloadArmsLength = ArmsLength;
		ExternalReloadRifleLength = RifleLength;
		ExternalReloadSourceRate = ReloadRateScale;
		ExternalArmsMesh->SetPlayRate(ArmsPlayRate);
		ExternalRifleMesh->SetPlayRate(RiflePlayRate);
		ExternalArmsMesh->PlayAnimation(ExternalArmsReloadAnim, false);
		ExternalRifleMesh->PlayAnimation(ExternalRifleReloadAnim, false);
		ExternalArmsMesh->SetPosition(0.0f, false);
		ExternalRifleMesh->SetPosition(0.0f, false);
		CurrentExternalArmsLoop = nullptr;
		CurrentExternalRifleAnim = ExternalRifleReloadAnim;
		UE_LOG(LogRC, Log, TEXT("WeaponViewmodel: FPSPack reload clip=%.2fs gameplay=%.2fs rates arms=%.3f rifle=%.3f"), ClipLength, ReloadTotal, ArmsPlayRate, RiflePlayRate);
		// World body plays MM_Rifle_Reload for the same window so the shadow
		// and the mirror show the reload.
		QueueWorldBodyAction(1, ReloadTotal);
		return;
	}
	// The gameplay timer must cover the complete authored clip. Previously it
	// ended at 1.6 s while MM_Rifle_Reload is 2.2 s, cutting away exactly the
	// part of the animation where the magazine is removed and inserted.
	ReloadTotal = AuthoredReloadLength > 0.05f ? AuthoredReloadLength : FMath::Max(0.05f, ReloadTime);
	ReloadLeft = ReloadTotal;
	// Authored reload clip on the FP arms and the world body (the body's
	// poseable overlay + mirror twin show it in third person). Additive
	// clips are skipped — they would evaluate as a broken standalone pose.
	// Reload is authored non-additive (verified AAT_NONE). Play it only on
	// the world body; the FP copy chain makes the hand motion visible.
	if (ArmsVM && ArmsReloadAnim)
	{
		// MM_Rifle_Reload is non-additive (verified AAT_NONE), so direct
		// single-node playback is valid and makes the hands perform the reload.
		ArmsVM->PlayAnimation(ArmsReloadAnim, false);
		CurrentArmsAnim = nullptr; // idle/jog resumes when bReloading clears
	}
	// World body plays MM_Rifle_Reload over the same window (shadow + mirror).
	QueueWorldBodyAction(1, ReloadTotal);
}

void URCWeaponComponent::TryMeleeSwing()
{
	if (SwingLeft > 0.0f)
	{
		return;
	}
	// Authored knife action: slash and stab alternate (the reference pack's
	// "two slashes + stab" structure). The clip owns the arm pose for its
	// length; damage lands at the authored contact frame.
	const bool bStab = bNextKnifeActionStab;
	UAnimationAsset* Action = bStab ? ExternalArmsKnifeStabAnim.Get() : ExternalArmsKnifeSlashAnim.Get();
	const float Rate = bStab ? KnifeStabClipRate : KnifeSlashClipRate;
	float ActionDur = 0.0f;
	if (bUseExternalFPSViewmodel && Action)
	{
		ActionDur = PlaySlotClip(Action, Rate, ERCWeaponSlot::Knife);
	}
	if (ActionDur > 0.05f)
	{
		bNextKnifeActionStab = !bStab;
		bSlotClipIsKnifeAction = true;
		bSlotClipHitApplied = false;
		SlotClipHitFraction = bStab ? KnifeStabHitFraction : KnifeSlashHitFraction;
		SwingLeft = ActionDur;
		SwingHitApplied = -1.0f; // the clip timeline drives the hit now
		PlayCue(TEXT("sfx_knife_swing"), 0.85f, 0.06f);
		QueueWorldBodyAction(2, ActionDur);
		UE_LOG(LogRC, Verbose,
			TEXT("WeaponSlot: knife %s clip=%s dur=%.2fs hit@%.2f"),
			bStab ? TEXT("STAB") : TEXT("SLASH"), *Action->GetName(), ActionDur,
			ActionDur * SlotClipHitFraction);
		return;
	}
	// Fallback (no authored clips): the old timers + procedural arm wiggle.
	SwingLeft = FMath::Max(0.05f, KnifeSwingTime);
	SwingHitApplied = -1.0f; // damage lands mid-swing
	PlayCue(TEXT("sfx_knife_swing"), 0.85f, 0.06f);
	// World body plays an unarmed attack clip for the same duration so the
	// knife swing shows in the shadow and the mirror.
	QueueWorldBodyAction(2, KnifeSwingTime);
	UE_LOG(LogRC, Verbose, TEXT("WeaponSlot: knife swing (slot=%d)"), (int32)ActiveSlot);
}

void URCWeaponComponent::SetActiveSlot(ERCWeaponSlot NewSlot, const TCHAR* Reason)
{
	const ERCWeaponSlot Old = ActiveSlot;
	ActiveSlot = NewSlot;

	// Leaving the grenade slot mid-throw (manual 1/2/Q): finish the throw
	// cleanly — the grenade still leaves the hand if it was pending, and the
	// authored throw clip is released back to the arms loop immediately.
	if (Old == ERCWeaponSlot::Grenade && NewSlot != ERCWeaponSlot::Grenade &&
		(bExternalThrowAnimActive || bGrenadeThrowPending))
	{
		if (bGrenadeThrowPending)
		{
			SpawnThrownGrenade(PendingGrenadeOrigin, PendingGrenadeRotation, PendingGrenadeVelocity);
			bGrenadeSpawnedThisThrow = true;
			bGrenadeThrowPending = false;
		}
		bExternalThrowAnimActive = false;
		GrenadeThrowLeft = 0.0f;
		bPendingAfterThrowSwitch = false;
		if (ExternalArmsMesh)
		{
			ExternalArmsMesh->SetPlayRate(1.0f);
		}
		CurrentExternalArmsLoop = nullptr;
	}
	// A manual switch cancels a queued auto-switch (it already happened).
	if (bPendingAfterThrowSwitch && NewSlot == PendingAfterThrowSlot)
	{
		bPendingAfterThrowSwitch = false;
	}

	// ---- Authored slot clips: reset any running one-shot ------------------
	// A slot change invalidates the clip that was driving the arms (a knife
	// slash, the old draw, a stale weapon shift) and any pending knife damage:
	// the new slot's transition clip must own the pose from frame 0.
	{
		const bool bSlotChanged = (Old != NewSlot);
		if (bSlotChanged)
		{
			bExternalSlotClipActive = false;
			bSlotClipIsKnifeAction = false;
			bSlotClipHitApplied = false;
			bWeaponShiftActive = false;
			SlotClipLeft = 0.0f;
			SlotClipTotal = 0.0f;
			bExternalThrowAnimActive = false;
			// A cancelled knife action must not leave the old timers running.
			SwingLeft = 0.0f;
			SwingHitApplied = -1.0f;
			CurrentExternalArmsLoop = nullptr;
			if (ExternalArmsMesh)
			{
				ExternalArmsMesh->SetPlayRate(1.0f);
			}
		}
	}

	// Cancelling reload/aim when the rifle leaves the hands; the ammo state is
	// untouched so a later re-equip resumes exactly where it was.
	if (NewSlot != ERCWeaponSlot::Rifle)
	{
		bReloading = false;
		ReloadLeft = 0.0f;
		bAiming = false;
		AimAlpha = 0.0f;
		if (ViewCam)
		{
			ViewCam->SetFieldOfView(HipFov);
		}
	}
	// The rifle viewmodel is the pelvis item bone rig; the knife shares the
	// same arms. Visibility is applied here and re-asserted in UpdateViewmodel.
	const bool bRifle = (NewSlot == ERCWeaponSlot::Rifle);
	if (KnifeMesh)   { KnifeMesh->SetVisibility(NewSlot == ERCWeaponSlot::Knife); }
	if (GrenadeMesh) { GrenadeMesh->SetVisibility(NewSlot == ERCWeaponSlot::Grenade); }
	if (bUseExternalFPSViewmodel)
	{
		if (ExternalRifleMesh) { ExternalRifleMesh->SetVisibility(bRifle); }
	}
	else if (RifleMesh)
	{
		RifleMesh->SetVisibility(bRifle);
		if (MagazineMesh) { MagazineMesh->SetVisibility(bRifle); }
	}
	if (FlashlightMesh)
	{
		// The weapon light body rides the rifle, so it hides with it.
		FlashlightMesh->SetVisibility(bRifle);
	}
	if (Old != NewSlot)
	{
		UE_LOG(LogRC, Log, TEXT("WeaponSlot: %d -> %d (%s) grenades=%d ammo=%d/%d"),
			(int32)Old, (int32)NewSlot, Reason ? Reason : TEXT("?"),
			GrenadeCount, RoundsInMag, ReserveRounds);
	}

	// ---- Authored transition clip: draw (knife) or lower-and-raise (shift) --
	// Played on every real slot change so the stance never snaps: the knife
	// gets its dedicated draw-from-the-belt clip, every other switch gets the
	// generic weapon-shift. Each one-shot holds the arms pose for its length
	// and then UpdateExternalFPSViewmodel falls back to the new slot's idle loop.
	if (Old != NewSlot && bUseExternalFPSViewmodel && ExternalArmsMesh)
	{
		UAnimationAsset* Transition = nullptr;
		const TCHAR* Kind = TEXT("shift");
		if (NewSlot == ERCWeaponSlot::Knife && ExternalArmsKnifeDrawAnim)
		{
			Transition = ExternalArmsKnifeDrawAnim;
			Kind = TEXT("knife-draw");
			bWeaponShiftActive = false;
		}
		else if (ExternalArmsWeaponShiftAnim)
		{
			Transition = ExternalArmsWeaponShiftAnim;
			Kind = TEXT("shift");
			bWeaponShiftActive = true;
		}
		if (Transition)
		{
			const float Rate = (NewSlot == ERCWeaponSlot::Knife && Transition == ExternalArmsKnifeDrawAnim)
				? KnifeDrawClipRate : WeaponShiftClipRate;
			// SlotClipSlot must already name the NEW slot: UpdateSlotClip uses
			// it to decide which idle loop resumes when the clip ends.
			const float Dur = PlaySlotClip(Transition, Rate, NewSlot);
			if (Dur > 0.0f)
			{
				UE_LOG(LogRC, Log,
					TEXT("WeaponSlot: %s transition clip=%s rate=%.2f dur=%.2fs (slot %d)"),
					Kind, *Transition->GetName(), Rate, Dur, (int32)NewSlot);
			}
		}
	}
	// Numeric placement proof on every knife activation: where the component
	// is, how far it is from the camera, and where both ends of the long axis
	// actually land in the world (so "is the blade in front of the fist?" is
	// answerable from the log without seeing the screen).
	if (NewSlot == ERCWeaponSlot::Knife && KnifeMesh)
	{
		const FTransform KXf = KnifeMesh->GetComponentTransform();
		const FVector KLoc = KXf.GetLocation();
		const float CamDist = ViewCam ? FVector::Dist(KLoc, ViewCam->GetComponentLocation()) : -1.0f;
		FVector NegEnd = KLoc;
		FVector PosEnd = KLoc;
		if (const UStaticMesh* KMesh = KnifeMesh->GetStaticMesh())
		{
			const FBoxSphereBounds KB = KMesh->GetBounds();
			const FVector KE = KB.BoxExtent;
			const float Longest = FMath::Max3(KE.X, KE.Y, KE.Z);
			// Component-local axis that matches the mesh's longest extent.
			// UE component axes: X = ForwardVector, Y = RightVector, Z = UpVector.
			// (The previous code used UpVector for the mesh Y long axis, which
			// reported a vertical knife for a horizontally-lying one.)
			FVector Axis = FVector::ForwardVector;
			if (Longest == KE.Y) { Axis = FVector::RightVector; }
			else if (Longest == KE.Z) { Axis = FVector::UpVector; }
			NegEnd = KXf.TransformPosition(KB.Origin - Axis * Longest);
			PosEnd = KXf.TransformPosition(KB.Origin + Axis * Longest);
		}
		const FVector CamLoc = ViewCam ? ViewCam->GetComponentLocation() : FVector::ZeroVector;
		const float NegToCam = ViewCam ? FVector::Dist(NegEnd, CamLoc) : -1.0f;
		const float PosToCam = ViewCam ? FVector::Dist(PosEnd, CamLoc) : -1.0f;
		UE_LOG(LogRC, Display,
			TEXT("WeaponSlot: KNIFE active world=%s camDist=%.1f cm | longAxis==%s "
				"negEnd=%s (camDist=%.1f) posEnd=%s (camDist=%.1f) | "
				"NEG-CLOSER-TO-CAM=%d  (1 => -Y end is the near/blade-tip end)"),
			*KLoc.ToString(), CamDist, TEXT("Y"),
			*NegEnd.ToString(), NegToCam, *PosEnd.ToString(), PosToCam,
			NegToCam < PosToCam ? 1 : 0);
	}
}

void URCWeaponComponent::SelectSlotRifle()
{
	SetActiveSlot(ERCWeaponSlot::Rifle, TEXT("key1"));
}

void URCWeaponComponent::SelectSlotKnife()
{
	SetActiveSlot(ERCWeaponSlot::Knife, TEXT("key2"));
}

void URCWeaponComponent::SelectSlotGrenade()
{
	SetActiveSlot(ERCWeaponSlot::Grenade, TEXT("key3"));
}

void URCWeaponComponent::QuickSwapWeapon()
{
	// Q toggles rifle <-> knife; from the grenade slot it returns to the rifle.
	if (ActiveSlot == ERCWeaponSlot::Rifle)
	{
		SetActiveSlot(ERCWeaponSlot::Knife, TEXT("quickswap"));
	}
	else
	{
		SetActiveSlot(ERCWeaponSlot::Rifle, TEXT("quickswap"));
	}
}

void URCWeaponComponent::AddGrenades(int32 Count)
{
	if (Count <= 0)
	{
		return;
	}
	const int32 Before = GrenadeCount;
	GrenadeCount = FMath::Clamp(GrenadeCount + Count, 0, MaxGrenades);
	UE_LOG(LogRC, Log, TEXT("WeaponSlot: grenades %d -> %d (+%d, max %d)"),
		Before, GrenadeCount, Count, MaxGrenades);
	if (GrenadeCount > 0 && ActiveSlot == ERCWeaponSlot::Rifle && RoundsInMag <= 0 && ReserveRounds <= 0)
	{
		SetActiveSlot(ERCWeaponSlot::Grenade, TEXT("auto:only-grenade-left"));
	}
}

void URCWeaponComponent::SpawnThrownGrenade(const FVector& Start, const FRotator& Rot, const FVector& Velocity)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Owner;
	SpawnParams.Instigator = Cast<APawn>(Owner);
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ARCGrenadeProjectile* Grenade = World->SpawnActor<ARCGrenadeProjectile>(
		ARCGrenadeProjectile::StaticClass(), Start, Rot, SpawnParams))
	{
		Grenade->FuseSeconds = GrenadeFuseSeconds;
		Grenade->BlastRadiusCm = GrenadeBlastRadiusCm;
		Grenade->InnerLethalRadiusCm = GrenadeInnerLethalRadiusCm;
		Grenade->MaxDamage = GrenadeMaxDamage;
		Grenade->SelfDamageScale = GrenadeSelfDamageScale;
		Grenade->FlashIntensity = GrenadeFlashIntensity;
		Grenade->FlashDuration = GrenadeFlashDuration;
		Grenade->FlashRadiusCm = GrenadeFlashRadiusCm;
		Grenade->Restitution = GrenadeRestitution;
		Grenade->KnockbackImpulse = GrenadeKnockback;
		Grenade->InnerGibRadiusCm = GrenadeInnerLethalRadiusCm * 0.85f;
		Grenade->Launch(Velocity, Owner);
		UE_LOG(LogRC, Display,
			TEXT("Grenade: spawned projectile at %s (hand origin) fuse=%.2fs vel=%s"),
			*Start.ToCompactString(), GrenadeFuseSeconds, *Velocity.ToCompactString());
	}
}

bool URCWeaponComponent::ThrowGrenade()
{
	if (GrenadeCount <= 0 || !ViewCam)
	{
		return false;
	}
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return false;
	}
	GrenadeCount = FMath::Max(0, GrenadeCount - 1);
	bGrenadeSpawnedThisThrow = false;
	bGrenadeThrowPending = false;

	// Velocity: camera forward (flattened a touch) + upward arc, launched from
	// the throwing hand so it clears the capsule. The thrower's own movement
	// velocity is inherited (capped) so a running or sprinting throw carries
	// its momentum instead of dropping straight down relative to the ground.
	const FVector Fwd = ViewCam->GetForwardVector();
	FVector Flat = FVector(Fwd.X, Fwd.Y, 0.0f).GetSafeNormal();
	if (Flat.IsNearlyZero()) { Flat = Fwd; }
	const FVector Aim = Flat * GrenadeThrowSpeed + FVector::UpVector * GrenadeThrowUpSpeed;
	FVector Inherited = FVector::ZeroVector;
	if (const ACharacter* Char = Cast<ACharacter>(Owner))
	{
		Inherited = Char->GetVelocity() * FMath::Clamp(GrenadeThrowInheritVelocity, 0.0f, 1.0f);
		const float Capsq = Inherited.SizeSquared();
		const float Cap = FMath::Max(0.0f, GrenadeThrowInheritCapCmS);
		if (Cap > 0.0f && Capsq > Cap * Cap)
		{
			Inherited = Inherited.GetSafeNormal() * Cap;
		}
		Inherited.Z = 0.0f; // vertical player motion is handled by the arc
	}
	const FVector Velocity = Aim + Inherited;

	// Release origin: the LIVE in-hand grenade position when we have one (so the
	// projectile starts exactly where the visible grenade was, never a jump);
	// otherwise the visible hand grip, then the camera as a last resort.
	FVector Start = ViewCam->GetComponentLocation() + Fwd * 60.0f;
	if (GrenadeMesh && GrenadeMesh->IsRegistered())
	{
		Start = GrenadeMesh->GetComponentLocation();
	}
	else
	{
		bool bGripValid = false;
		const FVector Grip = ComputeLeftHandGripWorld(bGripValid);
		if (bGripValid)
		{
			Start = Grip;
		}
	}
	bGrenadePinPulled = false;

	// Authored throw clip (FP_Arms_GrenadeThrow) on the external FPSPack arms:
	// play it one-shot and hold the arms pose until the timeline runs out.
	// The projectile leaves the hand at the release frame instead of at the
	// button press, so the arm actually throws the grenade.
	float ClipLength = 0.0f;
	if (const UAnimSequence* ThrowSeq = Cast<UAnimSequence>(ExternalArmsThrowAnim))
	{
		ClipLength = ThrowSeq->GetPlayLength();
	}
	if (bUseExternalFPSViewmodel && ExternalArmsMesh && ExternalArmsThrowAnim && ClipLength > 0.05f)
	{
		const float Rate = FMath::Max(0.25f, GrenadeThrowClipRate);
		GrenadeThrowTotal = FMath::Max(0.05f, ClipLength / Rate);
		GrenadeThrowLeft = GrenadeThrowTotal;
		ExternalArmsMesh->SetPlayRate(Rate);
		ExternalArmsMesh->PlayAnimation(ExternalArmsThrowAnim, false);
		ExternalArmsMesh->SetPosition(0.0f, false);
		CurrentExternalArmsLoop = nullptr;
		bExternalThrowAnimActive = true;
		// Release point: the source OverhandThrow lets go around frame 16/32.
		bGrenadeThrowPending = true;
		PendingGrenadeReleaseAt = GrenadeThrowTotal * FMath::Clamp(GrenadeThrowReleaseFraction, 0.0f, 1.0f);
		PendingGrenadeOrigin = Start;
		PendingGrenadeRotation = Fwd.Rotation();
		PendingGrenadeVelocity = Velocity;
		UE_LOG(LogRC, Log, TEXT("WeaponSlot: grenade throw clip=%s len=%.2fs rate=%.2f gameplay=%.2fs release@%.2fs"),
			*ExternalArmsThrowAnim->GetName(), ClipLength, Rate, GrenadeThrowTotal, PendingGrenadeReleaseAt);
		// World body throws with the same timing (shadow + mirror).
		QueueWorldBodyAction(3, GrenadeThrowTotal);
		// Decide now whether the clip actually shows the throw or whether the
		// procedural arm motion has to drive it.
		UpdateThrowArmVisibility();
	}
	else
	{
		// No clip (fallback viewmodel): the procedural overhand motion drives the
		// arms, and the projectile still leaves the hand at the whip moment
		// (GrenadeThrowReleaseFraction of the timeline, 0.55 = just after the
		// overhand snap) so the windup is visible.
		GrenadeThrowTotal = FMath::Max(0.05f, GrenadeThrowAnimTime);
		GrenadeThrowLeft = GrenadeThrowTotal;
		bExternalThrowAnimActive = false;
		ThrowProceduralWeight = 1.0f;
		bThrowUsesRightHand = false;
		bGrenadeThrowPending = true;
		PendingGrenadeReleaseAt = GrenadeThrowTotal * 0.55f;
		PendingGrenadeOrigin = Start;
		PendingGrenadeRotation = Fwd.Rotation();
		PendingGrenadeVelocity = Velocity;
		// World body still plays the arm clip for the same window.
		QueueWorldBodyAction(3, GrenadeThrowTotal);
	}
	UE_LOG(LogRC, Verbose, TEXT("WeaponSlot: grenade thrown, %d left"), GrenadeCount);

	// When count hits 0, drop back to the rifle (or the knife if the rifle is dry).
	// While the authored clip is playing the switch waits for the follow-through
	// (see UpdateGrenadeThrow): switching now would show the rifle in front of
	// the throwing arms. The fallback wiggle keeps the old immediate switch.
	if (GrenadeCount <= 0)
	{
		const bool bRifleDry = (RoundsInMag <= 0 && ReserveRounds <= 0);
		const ERCWeaponSlot Next = bRifleDry ? ERCWeaponSlot::Knife : ERCWeaponSlot::Rifle;
		const TCHAR* Why = bRifleDry ? TEXT("auto:no-grenades-rifle-dry") : TEXT("auto:no-grenades");
		if (bExternalThrowAnimActive)
		{
			bPendingAfterThrowSwitch = true;
			PendingAfterThrowSlot = Next;
			PendingAfterThrowReason = Why;
		}
		else
		{
			SetActiveSlot(Next, Why);
		}
	}
	return true;
}

void URCWeaponComponent::UpdateGrenadeThrow(float DeltaTime)
{
	if (GrenadeThrowLeft <= 0.0f && !bGrenadeThrowPending && !bExternalThrowAnimActive)
	{
		return;
	}
	if (GrenadeThrowLeft > 0.0f)
	{
		GrenadeThrowLeft = FMath::Max(0.0f, GrenadeThrowLeft - DeltaTime);
	}
	// Re-evaluate WHICH hand is throwing every tick: the authored clip lifts
	// hand_r into the frustum only part-way through, so the decision has to
	// follow the pose rather than a one-time check.
	UpdateThrowArmVisibility();
	// Keep the release origin on the LIVE in-hand grenade: the projectile then
	// spawns from exactly where the visible grenade was on the release frame,
	// so the hand-off is seamless (no jump).
	const float Elapsed = GrenadeThrowTotal - GrenadeThrowLeft;
	if (GrenadeMesh && GrenadeMesh->IsRegistered()
		&& (GrenadeMesh->IsVisible() || bThrowUsesRightHand))
	{
		PendingGrenadeOrigin = GrenadeMesh->GetComponentLocation();
		PendingGrenadeRotation = GrenadeMesh->GetComponentRotation();
	}
	// Pin pull: one click cue shortly after the windup starts. Reuses an
	// already-imported 2D cue (GrenadePinPullCue) -- no new asset needed.
	if (!bGrenadePinPulled && GrenadeThrowTotal > 0.05f
		&& Elapsed >= GrenadeThrowTotal * FMath::Clamp(GrenadePinPullFraction, 0.0f, 1.0f))
	{
		bGrenadePinPulled = true;
		PlayCue(*GrenadePinPullCue.ToString(), 0.75f, 0.06f);
		UE_LOG(LogRC, Display, TEXT("Grenade: pin pulled at %.2fs (cue=%s)"),
			Elapsed, *GrenadePinPullCue.ToString());
	}
	// Delay-spawned projectile: leaves the hand at the release frame.
	if (bGrenadeThrowPending)
	{
		if (Elapsed >= PendingGrenadeReleaseAt)
		{
			SpawnThrownGrenade(PendingGrenadeOrigin, PendingGrenadeRotation, PendingGrenadeVelocity);
			bGrenadeSpawnedThisThrow = true;
			bGrenadeThrowPending = false;
			// The in-hand viewmodel grenade becomes the projectile: hide it so
			// the hand follows through empty.
			if (GrenadeMesh)
			{
				GrenadeMesh->SetVisibility(false);
			}
			UE_LOG(LogRC, Display,
				TEXT("Grenade: released at %.2fs from %s vel=%s"),
				Elapsed, *PendingGrenadeOrigin.ToCompactString(),
				*PendingGrenadeVelocity.ToCompactString());
		}
	}
	if (GrenadeThrowLeft <= 0.0f && bExternalThrowAnimActive)
	{
		// Clip finished: hand the arms back to the locomotion loop next tick.
		bExternalThrowAnimActive = false;
		if (ExternalArmsMesh)
		{
			ExternalArmsMesh->SetPlayRate(1.0f);
		}
		CurrentExternalArmsLoop = nullptr;
		if (bPendingAfterThrowSwitch)
		{
			bPendingAfterThrowSwitch = false;
			SetActiveSlot(PendingAfterThrowSlot, *PendingAfterThrowReason);
		}
		else if (GrenadeMesh && ActiveSlot == ERCWeaponSlot::Grenade && GrenadeCount > 0)
		{
			// Another grenade is still in the pouch: put it back in the hand.
			GrenadeMesh->SetVisibility(true);
		}
	}
}

void URCWeaponComponent::SetAiming(bool bNewAim)
{
	// Only the rifle can aim: the knife and grenade slots have no scope. The
	// old bMeleeOnly gate is subsumed by the slot state machine.
	bAiming = bNewAim && ActiveSlot == ERCWeaponSlot::Rifle && !bMeleeOnly;
}

void URCWeaponComponent::AddReserveAmmo(int32 Rounds)
{
	const int32 Before = ReserveRounds;
	ReserveRounds = FMath::Max(0, ReserveRounds + Rounds);
	bMeleeOnly = (RoundsInMag <= 0 && ReserveRounds <= 0);
	// A magazine arriving while the knife is out auto-switches back to the
	// rifle and starts the reload immediately.
	if (ReserveRounds > Before && ActiveSlot == ERCWeaponSlot::Knife && RoundsInMag < MagazineSize)
	{
		SetActiveSlot(ERCWeaponSlot::Rifle, TEXT("auto:ammo-acquired"));
		TryReload();
	}
}

void URCWeaponComponent::SetFireHeld(bool bHeld)
{
	bFireHeld = bHeld;
	if (bHeld)
	{
		TryFire(); // first burst lands on the press frame itself
	}
}

void URCWeaponComponent::ToggleWeaponLight()
{
	SetWeaponLightEnabled(!bWeaponLightOn);
}

void URCWeaponComponent::SetWeaponLightEnabled(bool bEnabled)
{
	if (bEnabled == bWeaponLightOn)
	{
		return; // no-op: never log or re-trigger the flicker for a same-state call
	}
	ApplyWeaponLightState(bEnabled, TEXT("manual(F)"));
}

void URCWeaponComponent::ApplyWeaponLightState(bool bEnabled, const TCHAR* Reason)
{
	bWeaponLightOn = bEnabled;
	if (WeaponLight)
	{
		WeaponLight->SetVisibility(bEnabled);
	}
	// Turn-ON: arm the flicker-in timeline (it ends at full intensity).
	// Turn-OFF: instant, no flicker (the light simply goes dark).
	if (bEnabled)
	{
		WeaponLightFlickerLeft = FMath::Max(0.0f, FlashlightFlickerSeconds);
		if (WeaponLightFlickerLeft <= 0.0f && WeaponLight)
		{
			WeaponLight->SetIntensity(WeaponLightIntensityCd);
		}
	}
	else
	{
		WeaponLightFlickerLeft = 0.0f;
		if (WeaponLight)
		{
			WeaponLight->SetIntensity(0.0f);
		}
	}
	// One line per transition (never per tick): state + everything needed to
	// tell "logic ran but the light is dead" from "logic never ran".
	UE_LOG(LogRC, Log,
		TEXT("WeaponFlashlight: %s -> %s (%s) valid=%d registered=%d vis=%d intensity=%.0f mobility=%d"),
		bEnabled ? TEXT("OFF") : TEXT("ON"), bEnabled ? TEXT("ON") : TEXT("OFF"), Reason,
		WeaponLight ? 1 : 0,
		(WeaponLight && WeaponLight->IsRegistered()) ? 1 : 0,
		(WeaponLight && WeaponLight->IsVisible()) ? 1 : 0,
		WeaponLight ? WeaponLight->Intensity : 0.0f,
		WeaponLight ? (int32)WeaponLight->Mobility : -1);
	// Click cue on every real state change (2D, so it reads as the player's own
	// switch); missing wave is a silent no-op inside the bank.
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		Audio->Play2D(FName(TEXT("sfx_flashlight_click")), 0.8f, 0.04f);
	}
}

void URCWeaponComponent::UpdateWeaponLight(float DeltaTime)
{
	// Only the locally controlled player has a viewmodel + light; AI clones
	// (same component class) have no WeaponLight and must not log or click.
	if (!WeaponLight)
	{
		return;
	}
	// ---- 1. Day/night auto switching with hysteresis ----
	// The day-night director is one actor in the world; look it up lazily and
	// only re-touch it when the player actually crosses a threshold. Inside the
	// 0.35..0.50 band nothing is forced, so the F override sticks there.
	// Off at spawn is guaranteed: progress starts at 0 (bright day).
	if (UWorld* World = GetWorld())
	{
		if (!DayNightCycle.IsValid())
		{
			for (TActorIterator<ARCDayNightCycle> It(World); It; ++It)
			{
				DayNightCycle = *It;
				break;
			}
		}
		if (const ARCDayNightCycle* Cycle = DayNightCycle.Get())
		{
			const float Progress = Cycle->GetProgress();
			if (!FMath::IsNearlyEqual(Progress, LastNightProgress, 0.0001f))
			{
				LastNightProgress = Progress;
				if (Progress >= FlashlightAutoOnProgress && !bWeaponLightOn)
				{
					ApplyWeaponLightState(true, TEXT("auto:night"));
				}
				else if (Progress <= FlashlightAutoOffProgress && bWeaponLightOn)
				{
					ApplyWeaponLightState(false, TEXT("auto:day"));
				}
			}
		}
	}

	// ---- 2. Turn-ON flicker-in (only while the timeline is running) ----
	if (WeaponLightFlickerLeft > 0.0f)
	{
		WeaponLightFlickerLeft = FMath::Max(0.0f, WeaponLightFlickerLeft - DeltaTime);
		if (WeaponLight)
		{
			const float Duration = FMath::Max(0.01f, FlashlightFlickerSeconds);
			const float T = 1.0f - FMath::Clamp(WeaponLightFlickerLeft / Duration, 0.0f, 1.0f);
			// Four quick pulses settling to full: dark -> flash -> dip -> flash
			// -> dip -> steady. Reads as a bulb filament striking on.
			float Scale;
			if (T < 0.18f)      { Scale = 0.85f; }
			else if (T < 0.40f) { Scale = 0.15f; }
			else if (T < 0.60f) { Scale = 1.0f; }
			else if (T < 0.76f) { Scale = 0.40f; }
			else                { Scale = FMath::Lerp(0.40f, 1.0f, (T - 0.76f) / 0.24f); }
			WeaponLight->SetIntensity(WeaponLightIntensityCd * Scale);
			if (WeaponLightFlickerLeft <= 0.0f)
			{
				WeaponLight->SetIntensity(WeaponLightIntensityCd);
			}
		}
	}
}

void URCWeaponComponent::PlayCue(const TCHAR* Cue, float Volume, float PitchJitter)
{
	if (!Cue)
	{
		return;
	}
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		Audio->Play2D(FName(Cue), Volume, PitchJitter);
	}
}

void URCWeaponComponent::SetupSlotViewmodels()
{
	AActor* Owner = GetOwner();
	if (!Owner || KnifeMesh || GrenadeMesh)
	{
		return;
	}
	// Slot 2: knife. CC0 knife.fbx imported as SM_Knife (see
	// Content/Python/import_weapon_expansion.py). Attached to the same arms
	// item bone the rifle uses so the authored arm pose carries it; falls back
	// to the arms mesh root / camera when the external rig is absent.
	UStaticMesh* KnifeAsset = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(),
		nullptr, TEXT("/Game/RuinedCity/Weapons/SM_Knife.SM_Knife")));
	if (KnifeAsset)
	{
		KnifeMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("KnifeViewModel"));
		KnifeMesh->SetStaticMesh(KnifeAsset);
		KnifeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		KnifeMesh->SetGenerateOverlapEvents(false);
		KnifeMesh->SetCastShadow(false);
		KnifeMesh->SetOnlyOwnerSee(true);
		KnifeMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		USceneComponent* KnifeParent = nullptr;
		FName KnifeBone = NAME_None;
		if (ExternalArmsMesh)
		{
			KnifeParent = ExternalArmsMesh;
			const bool bHasItemBone = ExternalArmsMesh->GetBoneIndex(TEXT("hand_item_r")) != INDEX_NONE;
			KnifeBone = bHasItemBone ? FName(TEXT("hand_item_r")) : FName(TEXT("hand_r"));
			if (ExternalArmsMesh->GetBoneIndex(KnifeBone) == INDEX_NONE)
			{
				KnifeBone = NAME_None;
			}
		}
		else if (ArmsVM)
		{
			KnifeParent = ArmsVM;
		}
		else
		{
			KnifeParent = ViewCam;
		}
		if (KnifeParent)
		{
			KnifeMesh->SetupAttachment(KnifeParent, KnifeBone);
		}
		Owner->AddInstanceComponent(KnifeMesh);
		KnifeMesh->RegisterComponent();

		// ---- Unit fix only: NO speculative grip compensation ----
		// The source FBX is in the wrong units (measured half-extents
		// 177.9 x 1441.6 x 287.8 => a ~28.8 m knife along Y). Scale is derived
		// so the overall length becomes KnifeViewLengthCm (35 cm).
		// Placement follows the project's PROVEN rifle convention exactly
		// (AGENTS.md: attach to hand_item_r with ZERO translation and
		// FRotator(0,0,-90)).  Roll -90 makes the knife's BLADE (mesh -Y, the
		// 22 cm end) point along the barrel-forward axis measured from the
		// live debug snapshot; Roll +90 (the previous value) pointed the blade
		// backwards behind the camera, which is why the knife never appeared.
		// KnifeGripNudge lifts it into the bottom-right of the 85 deg FP view.
		const FBoxSphereBounds KnifeBounds = KnifeAsset->GetBounds();
		const FVector KnifeExt = KnifeBounds.BoxExtent;            // half-extents
		const float LongestExt = FMath::Max3(KnifeExt.X, KnifeExt.Y, KnifeExt.Z);
		const float DerivedScale = LongestExt > KINDA_SMALL_NUMBER
			? KnifeViewLengthCm / (2.0f * LongestExt) : KnifeViewScale;
		const float FinalScale = DerivedScale * KnifeViewScale;
		// Zero translation + small hand-authored nudge (KnifeGripNudge).
		KnifeMesh->SetRelativeLocationAndRotation(KnifeGripNudge, KnifeMeshRotation);
		KnifeMesh->SetRelativeScale3D(FVector(FinalScale));
		KnifeMesh->SetVisibility(false);
		// Long-axis reach either side of the pivot after scaling: tells us how
		// much knife extends forward of the fist vs back toward the wrist.
		const float PivotToNegY = (KnifeBounds.Origin.Y - KnifeExt.Y) * FinalScale;
		const float PivotToPosY = (KnifeBounds.Origin.Y + KnifeExt.Y) * FinalScale;
		UE_LOG(LogRC, Log,
			TEXT("WeaponSlot: knife mesh attached parent=%s bone=%s | src half-extent=(%.1f,%.1f,%.1f) "
				"derivedScale=%.5f finalScale=%.5f => world size=(%.1f,%.1f,%.1f) cm "
				"pivotToNegY=%.2f pivotToPosY=%.2f relLoc=%s rot=%s"),
			KnifeParent ? *KnifeParent->GetName() : TEXT("<none>"),
			KnifeBone.IsNone() ? TEXT("<component>") : *KnifeBone.ToString(),
			KnifeExt.X, KnifeExt.Y, KnifeExt.Z, DerivedScale, FinalScale,
			KnifeExt.X * 2.0f * FinalScale, KnifeExt.Y * 2.0f * FinalScale, KnifeExt.Z * 2.0f * FinalScale,
			PivotToNegY, PivotToPosY,
			*KnifeGripNudge.ToString(), *KnifeMeshRotation.ToString());
	}
	else
	{
		UE_LOG(LogRC, Warning,
			TEXT("WeaponSlot: SM_Knife missing - knife slot keeps the procedural swing with no visible blade"));
	}

	// Slot 3: grenade in hand. Same SM_Mk2Grenade asset the projectile uses.
	UStaticMesh* GrenadeAsset = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(),
		nullptr, TEXT("/Game/RuinedCity/Weapons/SM_Mk2Grenade.SM_Mk2Grenade")));
	if (GrenadeAsset)
	{
		GrenadeMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("GrenadeViewModel"));
		GrenadeMesh->SetStaticMesh(GrenadeAsset);
		GrenadeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GrenadeMesh->SetGenerateOverlapEvents(false);
		GrenadeMesh->SetCastShadow(false);
		GrenadeMesh->SetOnlyOwnerSee(true);
		GrenadeMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		USceneComponent* GrenadeParent = nullptr;
		FName GrenadeBone = NAME_None;
		if (ExternalArmsMesh)
		{
			GrenadeParent = ExternalArmsMesh;
			const bool bHasHand = ExternalArmsMesh->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE;
			GrenadeBone = bHasHand ? FName(TEXT("hand_r")) : NAME_None;
		}
		else if (ArmsVM)
		{
			GrenadeParent = ArmsVM;
		}
		else
		{
			GrenadeParent = ViewCam;
		}
		if (GrenadeParent)
		{
			GrenadeMesh->SetupAttachment(GrenadeParent, GrenadeBone);
		}
		Owner->AddInstanceComponent(GrenadeMesh);
		GrenadeMesh->RegisterComponent();
		// In hand, slightly ahead of the palm so it reads at the bottom-right.
		GrenadeMesh->SetRelativeLocationAndRotation(FVector(4.0f, 2.0f, 3.0f),
			FRotator(20.0f, 0.0f, 0.0f));
		GrenadeMesh->SetRelativeScale3D(FVector(1.0f));
		GrenadeMesh->SetVisibility(false);
		UE_LOG(LogRC, Log, TEXT("WeaponSlot: grenade mesh attached parent=%s bone=%s"),
			GrenadeParent ? *GrenadeParent->GetName() : TEXT("<none>"),
			GrenadeBone.IsNone() ? TEXT("<component>") : *GrenadeBone.ToString());
	}
	else
	{
		UE_LOG(LogRC, Warning,
			TEXT("WeaponSlot: SM_Mk2Grenade missing - grenade slot has no visible grenade model"));
	}
}

void URCWeaponComponent::SetupFlashlightMesh(USceneComponent* ParentRifle,
	FName ParentBone, const FVector& LocalOffset, const FRotator& LocalRotation, float Scale)
{
	AActor* Owner = GetOwner();
	if (!Owner || !ParentRifle || FlashlightMesh)
	{
		return;
	}
	// CC0 source asset imported by Content/Python/import_flashlight_mesh.py:
	// real-world metres, +Z forward, 4 x 6 x 10 cm. Optional: when the asset
	// has not been imported yet we log once and the viewmodel is untouched.
	UStaticMesh* MeshAsset = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(),
		nullptr, TEXT("/Game/RuinedCity/Weapons/SM_FlashlightAttachment.SM_FlashlightAttachment")));
	if (!MeshAsset)
	{
		UE_LOG(LogRC, Warning,
			TEXT("WeaponFlashlight: SM_FlashlightAttachment missing - visible weapon-light body skipped (light still works)"));
		return;
	}
	FlashlightMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("WeaponFlashlightMesh"));
	FlashlightMesh->SetStaticMesh(MeshAsset);
	FlashlightMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlashlightMesh->SetGenerateOverlapEvents(false);
	// Owner-see like the rest of the viewmodel; it may cast a shadow.
	FlashlightMesh->SetOnlyOwnerSee(true);
	FlashlightMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FlashlightMesh->SetCastShadow(true);
	FlashlightMesh->SetupAttachment(ParentRifle, ParentBone);
	Owner->AddInstanceComponent(FlashlightMesh);
	FlashlightMesh->RegisterComponent();
	FlashlightMesh->SetRelativeLocationAndRotation(LocalOffset, LocalRotation);
	FlashlightMesh->SetRelativeScale3D(FVector(Scale));
	UE_LOG(LogRC, Log,
		TEXT("WeaponFlashlight: body mesh attached parent=%s bone=%s offset=%s rot=%s scale=%.2f"),
		*ParentRifle->GetName(), ParentBone.IsNone() ? TEXT("<component>") : *ParentBone.ToString(),
		*LocalOffset.ToString(), *LocalRotation.ToString(), Scale);
}

void URCWeaponComponent::ExecuteShot(int32 BurstRounds)
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || !ViewCam)
	{
		return;
	}
	// Gunfire audio: one one-shot per executed burst on the exact frame the
	// shot happens, so the sound can never lag the tracer nor stop while
	// rounds are still firing.
	PlayShotSound();
	const FVector Start = ViewCam->GetComponentLocation();
	FCollisionQueryParams QParams(SCENE_QUERY_STAT(RCWeaponShot), false, Owner);
	FCollisionObjectQueryParams ObjParams(ECC_Pawn);
	// Spread: tight while scoped, mild cone from the hip.
	const float SpreadDeg = bAiming ? 0.15f : 1.4f;
	FVector FarHit = Start + ViewCam->GetForwardVector() * ShotRangeCm;

	for (int32 I = 0; I < BurstRounds; ++I)
	{
		const FVector Dir = FMath::VRandCone(ViewCam->GetForwardVector(),
			FMath::DegreesToRadians(SpreadDeg));
		const FVector End = Start + Dir * ShotRangeCm;
		FHitResult WorldHit;
		World->LineTraceSingleByChannel(WorldHit, Start, End, ECC_WorldStatic, QParams);
		const float WorldDist = WorldHit.bBlockingHit ? WorldHit.Distance : ShotRangeCm;
		// Permanent bullet hole on world geometry (never on zombies/characters).
		if (WorldHit.bBlockingHit)
		{
			SpawnBulletDecal(WorldHit);
		}
		FHitResult Hit;
		if (World->LineTraceSingleByObjectType(Hit, Start, End, ObjParams, QParams)
			&& Hit.GetActor() != Owner && Hit.Distance <= WorldDist + 1.0f)
		{
			UGameplayStatics::ApplyPointDamage(Hit.GetActor(), BulletDamage, Dir,
				Hit, Owner->GetInstigatorController(), Owner, UDamageType::StaticClass());
			if (ACharacter* HitChar = Cast<ACharacter>(Hit.GetActor()))
			{
				if (UCharacterMovementComponent* Move = HitChar->GetCharacterMovement())
				{
					Move->AddImpulse(Dir * 180.0f + FVector::UpVector * 50.0f, true);
				}
			}
			if (Hit.Distance < (FarHit - Start).Size())
			{
				FarHit = Hit.ImpactPoint;
			}
		}
	}

	// Muzzle -> impact beam + flash + recoil + loud shot noise.
	const FVector FallbackMuzzle = RifleMesh
		? RifleMesh->GetComponentTransform().TransformPosition(MuzzleLocal)
		: Start;
	const FVector Muzzle = GetVisualMuzzleLocation(FallbackMuzzle);
	SpawnBeam(Muzzle, FarHit);
	MuzzleFlash = 1.0f;
	FlashLeft = 0.08f;
	Recoil += FVector(-5.0f, 0.0f, 1.2f);
	RecoilRot.Pitch += 4.0f;
	RecoilRot.Roll += FMath::FRandRange(-1.5f, 1.5f);
	if (URCNoiseSubsystem* Noise = World->GetSubsystem<URCNoiseSubsystem>())
	{
		Noise->EmitNoiseFromInstigator(Owner->GetActorLocation(), ShotNoiseRadiusM,
			1.0f, ERCNoiseSource::Player, Owner, TEXT("Gunshot"));
	}
}

void URCWeaponComponent::SpawnBeam(const FVector& From, const FVector& To)
{
	// Launch one traveling tracer streak from the muzzle toward the impact.
	// Purely cosmetic: the hit was already resolved by hitscan in ExecuteShot.
	const FVector Delta = To - From;
	const float Len = Delta.Size();
	if (TracerMeshes.Num() == 0 || Len < 5.0f)
	{
		return;
	}
	const int32 Index = NextTracerIndex % TracerMeshes.Num();
	NextTracerIndex = (Index + 1) % TracerMeshes.Num();
	FTracerState& S = Tracers[Index];
	S.bActive = true;
	S.Start = From;
	S.Dir = Delta / Len;
	// Start the streak just ahead of the muzzle so it never sits inside the gun.
	S.Distance = Len;
	S.Traveled = 0.0f;
	S.Age = 0.0f;
	if (UStaticMeshComponent* T = TracerMeshes[Index])
	{
		T->SetWorldLocation(From);
		T->SetWorldRotation(S.Dir.Rotation());
		T->SetWorldScale3D(FVector(TracerLengthCm / 100.0f,
			TracerWidthCm / 50.0f, TracerWidthCm / 50.0f));
		T->SetVisibility(true);
	}
	UE_LOG(LogRC, VeryVerbose, TEXT("Tracer: launched pool[%d] from=%s to=%s len=%.0f"),
		Index, *From.ToString(), *To.ToString(), Len);
}

void URCWeaponComponent::UpdateTracers(float DeltaTime)
{
	// Advance every live tracer along its fixed direction. Zero work when idle.
	for (int32 I = 0; I < Tracers.Num(); ++I)
	{
		FTracerState& S = Tracers[I];
		if (!S.bActive)
		{
			continue;
		}
		S.Age += DeltaTime;
		S.Traveled += TracerSpeedCmPerSec * DeltaTime;
		UStaticMeshComponent* T = TracerMeshes.IsValidIndex(I) ? TracerMeshes[I].Get() : nullptr;
		if (S.Age >= TracerMaxLife || S.Traveled >= S.Distance || T == nullptr)
		{
			S.bActive = false;
			if (T) { T->SetVisibility(false); }
			continue;
		}
		// Streak centre sits half a tracer length ahead of the head position.
		const float Head = FMath::Min(S.Traveled, S.Distance);
		const FVector Pos = S.Start + S.Dir * Head;
		T->SetWorldLocation(Pos);
		T->SetWorldRotation(S.Dir.Rotation());
		// Slight growth with distance travelled keeps the streak readable far away.
		const float Dist = FMath::Clamp(Head / 3000.0f, 0.0f, 1.0f);
		const float L = TracerLengthCm * FMath::Lerp(0.7f, 1.3f, Dist);
		const float W = TracerWidthCm * FMath::Lerp(0.8f, 1.15f, Dist);
		T->SetWorldScale3D(FVector(L / 100.0f, W / 50.0f, W / 50.0f));
	}
}

void URCWeaponComponent::ApplyKnifeDamage()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	UCameraComponent* Cam = Owner ? Owner->FindComponentByClass<UCameraComponent>() : nullptr;
	if (!Owner || !World || !Cam)
	{
		return;
	}
	const FVector Origin = Owner->GetActorLocation();
	const FVector Fwd = Cam->GetForwardVector();
	const float CosLimit = FMath::Cos(FMath::DegreesToRadians(KnifeHalfAngleDeg));
	int32 Hits = 0;
	for (TActorIterator<ARCZombieCharacter> It(World); It; ++It)
	{
		ARCZombieCharacter* Z = *It;
		if (!Z || Z->IsDead())
		{
			continue;
		}
		const FVector To = Z->GetActorLocation() - Origin;
		const float Dist = To.Size();
		if (Dist > KnifeRangeCm || Dist < 1.0f)
		{
			continue;
		}
		if (FVector::DotProduct(To / Dist, Fwd) < CosLimit)
		{
			continue;
		}
		UGameplayStatics::ApplyDamage(Z, KnifeDamage, Owner->GetInstigatorController(),
			Owner, UDamageType::StaticClass());
		if (UCharacterMovementComponent* Move = Z->GetCharacterMovement())
		{
			Move->AddImpulse(FVector(To.X, To.Y, 0.0f).GetSafeNormal() * 420.0f
				+ FVector::UpVector * 120.0f, true);
		}
		Hits++;
	}
	if (Hits > 0)
	{
		PlayCue(TEXT("sfx_knife_hit"), 1.0f, 0.05f);
		UE_LOG(LogRC, Verbose, TEXT("WeaponSlot: knife hit %d zombie(s)"), Hits);
	}
}

void URCWeaponComponent::ApplyMeleeDamage()
{
	ApplyKnifeDamage();
}

void URCWeaponComponent::SpawnBulletDecal(const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (!World || !Hit.bBlockingHit)
	{
		return;
	}
	// Bullet holes only on world geometry: never on characters/zombies.
	if (Cast<APawn>(Hit.GetActor()) != nullptr)
	{
		return;
	}
	if (!bDecalMaterialChecked)
	{
		bDecalMaterialChecked = true;
		BulletDecalMaterial = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(),
			nullptr, TEXT("/Game/RuinedCity/Weapons/M_RC_BulletHole_Decal.M_RC_BulletHole_Decal")));
		if (!BulletDecalMaterial)
		{
			UE_LOG(LogRC, Warning,
				TEXT("WeaponDecal: M_RC_BulletHole_Decal missing - bullet holes disabled (run import_weapon_expansion.py)"));
		}
	}
	if (!BulletDecalMaterial)
	{
		return;
	}
	const float HalfSize = FMath::Max(1.0f, BulletDecalSizeCm * 0.5f);
	const float Jitter = 1.0f + FMath::FRandRange(-BulletDecalJitter, BulletDecalJitter);
	// Decal projects along +X of its rotation: align that to the impact normal
	// and randomise the roll so repeated hits never look stamped.
	FRotator Rot = (-Hit.ImpactNormal).Rotation();
	Rot.Roll = FMath::FRandRange(0.0f, 360.0f);
	UGameplayStatics::SpawnDecalAtLocation(World, BulletDecalMaterial,
		FVector(HalfSize * Jitter), Hit.ImpactPoint, Rot, 0.0f);
}

void URCWeaponComponent::UpdateHudText()
{
	if (GEngine == nullptr)
	{
		return;
	}
	// Slot-aware debug line (superseded on screen by ARCPlayerHUD, but this is
	// the behaviour that used to scream "RIFLE: MELEE ONLY" while on knife).
	FString Line;
	FColor Color = FColor::Cyan;
	const int32 MagsLeft = ReserveRounds / FMath::Max(1, MagazineSize);
	switch (ActiveSlot)
	{
	case ERCWeaponSlot::Knife:
		Line = FString::Printf(TEXT("KNIFE   |   AMMO %d/%d   Mags: %d"), RoundsInMag, MagazineSize, MagsLeft);
		Color = FColor::White;
		break;
	case ERCWeaponSlot::Grenade:
		Line = FString::Printf(TEXT("GRENADES: %d   |   AMMO %d/%d   Mags: %d"),
			GrenadeCount, RoundsInMag, MagazineSize, MagsLeft);
		Color = FColor::Yellow;
		break;
	case ERCWeaponSlot::Rifle:
	default:
		if (RoundsInMag <= 0 && ReserveRounds <= 0)
		{
			// Rifle is bone dry and out of mags: the hint is only relevant
			// while the rifle is actually in hand.
			Line = TEXT("RIFLE: EMPTY  -  SWITCH TO KNIFE (2)");
			Color = FColor::Red;
		}
		else
		{
			Line = FString::Printf(TEXT("AMMO %d/%d   Mags left: %d%s"),
				RoundsInMag, MagazineSize, MagsLeft,
				bReloading ? TEXT("  [RELOADING]") : TEXT(""));
		}
		break;
	}
	GEngine->AddOnScreenDebugMessage(4114, 1.0f, Color, Line);
}

void URCWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FireCooldown = FMath::Max(0.0f, FireCooldown - DeltaTime);

	if (bViewmodelProbe && !bViewmodelProbeTriggered)
	{
		ViewmodelProbeTime += DeltaTime;
		if (ViewmodelProbeTime >= 1.5f)
		{
			bViewmodelProbeTriggered = true;
			RoundsInMag = 1;
			TryReload();
		}
	}

	if (bReloading)
	{
		ReloadLeft -= DeltaTime;
		// Drive both single-node clips from one shared source-time clock. This
		// preserves the authored frame-for-frame hand/magazine synchronization
		// while removing any one-frame or floating-point component drift.
		if (bUseExternalFPSViewmodel && ExternalArmsMesh && ExternalRifleMesh && ReloadTotal > 0.05f)
		{
			const float SourceTime = FMath::Max(0.0f, (ReloadTotal - ReloadLeft) * ExternalReloadSourceRate);
			if (ExternalReloadArmsLength > 0.05f)
			{
				ExternalArmsMesh->SetPosition(FMath::Min(SourceTime, ExternalReloadArmsLength), false);
			}
			if (ExternalReloadRifleLength > 0.05f)
			{
				ExternalRifleMesh->SetPosition(FMath::Min(SourceTime, ExternalReloadRifleLength), false);
			}
		}
		if (ReloadLeft <= 0.0f)
		{
			const int32 Need = MagazineSize - RoundsInMag;
			const int32 Take = FMath::Min(Need, ReserveRounds);
			RoundsInMag += Take;
			ReserveRounds -= Take;
			bReloading = false;
			bMeleeOnly = (RoundsInMag <= 0 && ReserveRounds <= 0);
			if (bUseExternalFPSViewmodel && ExternalArmsMesh && ExternalRifleMesh)
			{
				ExternalArmsMesh->SetPlayRate(1.0f);
				ExternalRifleMesh->SetPlayRate(1.0f);
				ExternalRifleMesh->PlayAnimation(ExternalRifleBaseAnim, true);
				CurrentExternalRifleAnim = ExternalRifleBaseAnim;
				CurrentExternalArmsLoop = nullptr;
			}
			if (ArmsVM)
			{
				ArmsVM->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			}
		}
	}
	if (SwingLeft > 0.0f && !bSlotClipIsKnifeAction)
	{
		// Legacy timer path (no authored knife clip): damage at 45% of the
		// fixed SwingTime window. With an authored KnifeSlash / KnifeStab clip
		// the hit is driven by UpdateSlotClip on the authored contact frame.
		SwingLeft -= DeltaTime;
		const float Progress = 1.0f - SwingLeft / FMath::Max(0.05f, KnifeSwingTime);
		if (SwingHitApplied < 0.0f && Progress >= 0.45f)
		{
			SwingHitApplied = Progress;
			ApplyMeleeDamage();
		}
	}
	UpdateTracers(DeltaTime);
	if (FlashLeft > 0.0f)
	{
		FlashLeft -= DeltaTime;
	}
	if (MuzzleLight)
	{
		// Fast flash: linear decay from full over MuzzleFlashDuration (~50 ms),
		// then exactly zero. No per-shot allocation, no shadows.
		MuzzleFlash = FMath::Max(0.0f, MuzzleFlash - DeltaTime / FMath::Max(0.01f, MuzzleFlashDuration));
		MuzzleLight->SetIntensity(MuzzleFlash * MuzzleFlashIntensity);
		if (MuzzleFlash > 0.0f)
		{
			// Snap the flash to the real viewmodel muzzle (not the camera eye).
			const FVector Fallback = RifleMesh
				? RifleMesh->GetComponentTransform().TransformPosition(MuzzleLocal)
				: (ViewCam ? ViewCam->GetComponentLocation() : FVector::ZeroVector);
			MuzzleLight->SetWorldLocation(GetVisualMuzzleLocation(Fallback));
		}
	}
	bMeleeOnly = (RoundsInMag <= 0 && ReserveRounds <= 0);
	if (bMeleeOnly && bAiming)
	{
		bAiming = false;
	}
	// Held trigger: keep bursting (each burst plays its own shot cue).
	if (bFireHeld)
	{
		TryFire();
	}
	// Gunfire audio is per-burst one-shot playback inside ExecuteShot; there is
	// no per-frame fire audio state to drive here.
	// ADS transition: 0->1 blends rifle pose and camera FOV into the scope.
	AimAlpha = FMath::Clamp(AimAlpha + (bAiming ? 1.0f : -1.0f) * DeltaTime * 6.0f, 0.0f, 1.0f);
	if (ViewCam)
	{
		ViewCam->SetFieldOfView(FMath::Lerp(HipFov, AimFov, AimAlpha));
	}
	UpdateViewmodel(DeltaTime);
	// Authored slot clips (knife slash/stab/draw, weapon shift) advance AFTER
	// the arms pose was advanced this tick: the knife hit lands on the authored
	// contact frame and the clip releases the arms back to the slot idle loop
	// when it ends.
	UpdateSlotClip(DeltaTime);
	// Held slot viewmodels are solved AFTER the arms transform (bob/swing) has
	// been updated this tick, so the knife / grenade ride the authored
	// right-hand grip point of the clips.
	UpdateHeldSlotViewmodel();
	// The throw timeline runs LAST so the release spawn reads the in-hand
	// grenade transform that was just solved this frame (exact hand-off).
	UpdateGrenadeThrow(DeltaTime);
	UpdateSlotShotProbe(DeltaTime);

	// Weapon flashlight: day/night auto switching + flicker-in. Cheap: one
	// nearly-equal float compare and nothing else while the flicker is idle.
	UpdateWeaponLight(DeltaTime);
}

UStaticMeshComponent* URCWeaponComponent::AttachRifleToBody(USkinnedMeshComponent* Body,
	AActor* Outer)
{
	if (Body == nullptr || Outer == nullptr)
	{
		return nullptr;
	}
	// Same rifle and socket as the fixed player viewmodel / Epic shooter
	// template. The mesh pivot is authored for HandGrip_R; normalizing or
	// counter-rotating it is what made third-person weapons point backward.
	static const TCHAR* Candidates[] = {
		TEXT("HandGrip_R"), TEXT("ik_hand_gun"), TEXT("weapon_r"), TEXT("hand_r") };
	FName Socket = TEXT("hand_r");
	for (const TCHAR* Candidate : Candidates)
	{
		if (Body->DoesSocketExist(Candidate))
		{
			Socket = Candidate;
			break;
		}
	}
	UStaticMesh* RifleAsset = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Game/Weapons/Rifle/Meshes/SM_Rifle.SM_Rifle")));
	if (RifleAsset == nullptr)
	{
		return nullptr;
	}
	UStaticMeshComponent* Rifle = NewObject<UStaticMeshComponent>(Outer, TEXT("SocketedRifle"));
	Rifle->SetStaticMesh(RifleAsset);
	Rifle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rifle->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	Rifle->SetRelativeScale3D(FVector(1.0f));
	Rifle->RegisterComponent();
	Rifle->AttachToComponent(Body,
		FAttachmentTransformRules(EAttachmentRule::SnapToTarget, true), Socket);
	UE_LOG(LogRC, Log, TEXT("SocketedRifle: %s attach=%s"),
		*Outer->GetName(), *Socket.ToString());
	return Rifle;
}

void URCWeaponComponent::PoseRifleOnHands(USkeletalMeshComponent* Body,
	UStaticMeshComponent* Rifle)
{
	if (Body == nullptr || Rifle == nullptr)
	{
		return;
	}
	const AActor* Owner = Rifle->GetOwner();
	const FVector Fwd = Owner ? Owner->GetActorForwardVector()
		: FVector::ForwardVector;
	const FVector Up = Owner ? Owner->GetActorUpVector() : FVector::UpVector;
	// Same model fix-up as the socket path: muzzle sits at the -end of the
	// longest model axis, so align that axis to +X then flip it forward.
	FRotator Align = FRotator::ZeroRotator;
	FVector ScaledOrigin = FVector::ZeroVector;
	float S = 1.0f;
	if (const UStaticMesh* Mesh = Rifle->GetStaticMesh())
	{
		const FBoxSphereBounds B = Mesh->GetBounds();
		const FVector Ext = B.BoxExtent * 2.0f;
		const float Longest = FMath::Max3(Ext.X, Ext.Y, Ext.Z);
		if (Longest == Ext.Y) { Align.Yaw = -90.0f; }
		else if (Longest == Ext.Z) { Align.Pitch = 90.0f; }
		Align.Yaw += 180.0f;
		S = Longest > KINDA_SMALL_NUMBER ? 70.0f / Longest : 1.0f;
		ScaledOrigin = B.Origin * S;
	}
	// Grip anchored to the right palm; barrel exactly along the character's
	// aim direction (actor forward) so the muzzle always matches facing.
	const FQuat GunQ = FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat();
	const FVector RHand = Body->GetSocketLocation(TEXT("hand_r"));
	const FQuat WorldQ = GunQ * FQuat(Align);
	// The grip/trigger sits ~15 cm behind the rifle's bounds centre and
	// ~5 cm below it: the palm lands on the pistol grip below the receiver
	// and the stock end (~20 cm behind the palm) reaches the shoulder.
	const FVector Pos = RHand + Fwd * 15.0f - Up * 5.0f
		- WorldQ.RotateVector(ScaledOrigin);
	Rifle->SetWorldLocationAndRotation(Pos, WorldQ);
	Rifle->SetWorldScale3D(FVector(S));
}

void URCWeaponComponent::SolveLeftHandGrip(USkeletalMeshComponent* Src,
	UPoseableMeshComponent* Pose, const FVector& GuardW, const FVector& Fwd,
	const FVector& Up, bool bCopyPose)
{
	if (Src == nullptr || Pose == nullptr)
	{
		return;
	}
	if (bCopyPose)
	{
		Pose->CopyPoseFromSkeletalComponent(Src);
	}
	const FName UB(TEXT("upperarm_l")), LB(TEXT("lowerarm_l")),
		HB(TEXT("hand_l"));
	const FTransform UT = Src->GetSocketTransform(UB);
	const FTransform LT = Src->GetSocketTransform(LB);
	const FTransform HT = Src->GetSocketTransform(HB);
	FVector OutJ, OutE;
	UKismetAnimationLibrary::K2_TwoBoneIK(UT.GetLocation(), LT.GetLocation(),
		HT.GetLocation(), LT.GetLocation() + (-Up * 20.0f - Fwd * 8.0f),
		GuardW, OutJ, OutE, false, 0.0f, 0.0f);
	const FQuat DUpper = FQuat::FindBetweenNormals(
		(LT.GetLocation() - UT.GetLocation()).GetSafeNormal(),
		(OutJ - UT.GetLocation()).GetSafeNormal());
	FTransform UTw = UT;
	UTw.SetRotation(DUpper * UT.GetRotation());
	Pose->SetBoneTransformByName(UB, UTw, EBoneSpaces::WorldSpace);
	const FQuat DLower = FQuat::FindBetweenNormals(
		(DUpper * (HT.GetLocation() - LT.GetLocation())).GetSafeNormal(),
		(OutE - OutJ).GetSafeNormal());
	FTransform LTw = LT;
	LTw.SetRotation(DLower * DUpper * LT.GetRotation());
	LTw.SetLocation(OutJ);
	Pose->SetBoneTransformByName(LB, LTw, EBoneSpaces::WorldSpace);
	// Position-only IK at the wrist: the authored rifle animation already
	// contains the correct palm and finger pose. Rotating/curling only the
	// proximal finger bones while their children keep the copied pose is what
	// produced the long "noodle" fingers, so those bones are left untouched.
	FTransform HTw = HT;
	HTw.SetRotation(DLower * DUpper * HT.GetRotation());
	HTw.SetLocation(OutE);
	Pose->SetBoneTransformByName(HB, HTw, EBoneSpaces::WorldSpace);
}

void URCWeaponComponent::UpdateReloadMagazine()
{
	if (MagazineMesh == nullptr)
	{
		return;
	}
	if (!bReloading)
	{
		MagazineMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		return;
	}

	const float T = FMath::Clamp((ReloadTotal - ReloadLeft) / FMath::Max(0.05f, ReloadTotal), 0.0f, 1.0f);
	// Keyed in normalized MM_Rifle_Reload time. The hand first pulls the magazine
	// down, holds it clear of the well, then brings a replacement up and seats it.
	// Rifle mesh space: +Y is along the barrel and -Z is out of the magazine well.
	static const float Times[] = { 0.00f, 0.16f, 0.34f, 0.52f, 0.66f, 0.82f, 0.92f, 1.00f };
	static const FVector Offsets[] = {
		FVector(0.0f, 0.0f, 0.0f),    // seated
		FVector(0.0f, 0.0f, 0.0f),    // gripped, still seated
		FVector(0.0f, 0.0f, -13.5f),  // pulled clear
		FVector(3.5f, -3.0f, -22.0f), // carried away/down
		FVector(2.0f, -1.0f, -18.0f), // replacement approaches
		FVector(0.0f, 0.0f, -5.0f),   // partially inserted
		FVector(0.0f, 0.0f, 0.0f),    // seated
		FVector(0.0f, 0.0f, 0.0f)
	};
	static const FRotator Rotations[] = {
		FRotator::ZeroRotator,
		FRotator::ZeroRotator,
		FRotator(8.0f, 0.0f, 0.0f),
		FRotator(24.0f, -14.0f, 10.0f),
		FRotator(15.0f, -8.0f, 5.0f),
		FRotator(3.0f, 0.0f, 0.0f),
		FRotator::ZeroRotator,
		FRotator::ZeroRotator
	};
	constexpr int32 KeyCount = 8;
	int32 Next = 1;
	while (Next < KeyCount - 1 && T > Times[Next])
	{
		++Next;
	}
	const int32 Prev = Next - 1;
	const float Span = FMath::Max(KINDA_SMALL_NUMBER, Times[Next] - Times[Prev]);
	float Alpha = FMath::Clamp((T - Times[Prev]) / Span, 0.0f, 1.0f);
	Alpha = Alpha * Alpha * (3.0f - 2.0f * Alpha); // smoothstep: no snapping at keys
	const FVector Offset = FMath::Lerp(Offsets[Prev], Offsets[Next], Alpha);
	const FRotator Rot(
		FMath::Lerp(Rotations[Prev].Pitch, Rotations[Next].Pitch, Alpha),
		FMath::Lerp(Rotations[Prev].Yaw, Rotations[Next].Yaw, Alpha),
		FMath::Lerp(Rotations[Prev].Roll, Rotations[Next].Roll, Alpha));

	// Rotate around the magazine centre rather than the rifle grip pivot:
	// X' = R*(X-C)+C+D, so the component translation is C+D-R*C.
	const FQuat Q = Rot.Quaternion();
	const FVector Pivot = MagazineCenterLocal;
	const FVector Location = Pivot + Offset - Q.RotateVector(Pivot);
	MagazineMesh->SetRelativeLocationAndRotation(Location, Rot);
}

void URCWeaponComponent::UpdateViewmodel(float DeltaTime)
{
	AActor* Owner = GetOwner();
	if (!Owner || !RifleMesh)
	{
		return;
	}
	// Locomotion bob: sway amplitude grows with ground speed, tilts on sprint.
	float Speed = 0.0f;
	bool bSprinting = false;
	if (const ACharacter* Char = Cast<ACharacter>(Owner))
	{
		if (const UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			Speed = Move->Velocity.Size2D();
		}
		if (const ARCPlayerCharacter* PC = Cast<ARCPlayerCharacter>(Char))
		{
			bSprinting = PC->IsSprinting();
		}
	}
	const float SpeedN = FMath::Clamp(Speed / 580.0f, 0.0f, 1.0f);
	// Locomotion pose is copied from ABP_TP_Rifle on the world body.

	BobPhase += DeltaTime * (4.0f + SpeedN * 7.0f);
	const FVector Bob(
		FMath::Sin(BobPhase * 0.5f) * (0.25f + SpeedN * 0.9f),
		FMath::Sin(BobPhase) * (0.2f + SpeedN * 0.7f),
		FMath::Abs(FMath::Sin(BobPhase)) * -(0.3f + SpeedN * 1.1f));
	const FRotator BobRot(0.0f, 0.0f, FMath::Sin(BobPhase) * SpeedN * 1.5f);

	// Recoil spring-back.
	Recoil = FMath::VInterpTo(Recoil, FVector::ZeroVector, DeltaTime, 12.0f);
	RecoilRot = FMath::RInterpTo(RecoilRot, FRotator::ZeroRotator, DeltaTime, 12.0f);

	if (bUseExternalFPSViewmodel)
	{
		UpdateExternalFPSViewmodel(DeltaTime, Speed, bSprinting);
		return;
	}

	FRotator Extra = FRotator::ZeroRotator;
	FVector ExtraLoc = FVector::ZeroVector;
	// Reload motion comes from the authored non-additive reload clip and
	// the animated ik_hand_gun item bone; no competing procedural offsets.
	// Sprint lower-and-tilt; sprinting always drops aim.
	if (bSprinting)
	{
		bAiming = false;
		Extra.Pitch -= 14.0f;
		Extra.Yaw += 12.0f;
		ExtraLoc.Y += 2.0f;
	}
	// Grenade throw: same windup -> overhand whip -> settle curve as the
	// external viewmodel arm rig.
	if (GrenadeThrowLeft > 0.0f)
	{
		const float Total = FMath::Max(0.05f, GrenadeThrowTotal > 0.0f ? GrenadeThrowTotal : GrenadeThrowAnimTime);
		const float T = FMath::Clamp(1.0f - GrenadeThrowLeft / Total, 0.0f, 1.0f);
		float Windup = 0.0f, Whip = 0.0f;
		if (T < 0.38f)
		{
			Windup = FMath::Sin((T / 0.38f) * PI * 0.5f);
		}
		else if (T < 0.55f)
		{
			const float W = (T - 0.38f) / 0.17f;
			Windup = 1.0f - W;
			Whip = FMath::Sin(W * PI * 0.5f);
		}
		else
		{
			const float S = (T - 0.55f) / 0.45f;
			Whip = FMath::Pow(1.0f - FMath::Clamp(S, 0.0f, 1.0f), 1.6f);
		}
		ExtraLoc += FVector(-11.0f * Windup + 17.0f * Whip, -4.0f * Windup + 3.0f * Whip,
			-6.0f * Windup + 9.0f * Whip);
		Extra.Pitch += 16.0f * Windup - 22.0f * Whip;
		Extra.Yaw += -9.0f * Windup + 7.0f * Whip;
		Extra.Roll += 10.0f * Windup - 6.0f * Whip;
	}
	// Melee swing: raise then sweep across.
	if (SwingLeft > 0.0f)
	{
		const float P = 1.0f - SwingLeft / FMath::Max(0.05f, KnifeSwingTime);
		const float Arc = P < 0.4f ? P / 0.4f : 1.0f - (P - 0.4f) / 0.6f;
		const float Sweep = P < 0.4f ? FMath::Lerp(55.0f, 55.0f, P / 0.4f)
			: FMath::Lerp(55.0f, -45.0f, (P - 0.4f) / 0.6f);
		Extra.Yaw += Sweep;
		Extra.Pitch -= Arc * 18.0f;
		ExtraLoc.X += Arc * 8.0f;
	}
	// Socket-local viewmodel motion. The rifle stays attached to the
	// animated ik_hand_gun item bone; bob/recoil are small additive offsets in
	// that bone frame rather than world-space overrides. At full scope the
	// rifle still hides so the reticle view stays clean.
	const float A = AimAlpha;
	const bool bRifleVisible = (A < 0.6f) && ActiveSlot == ERCWeaponSlot::Rifle;
	RifleMesh->SetVisibility(bRifleVisible);
	if (MagazineMesh)
	{
		MagazineMesh->SetVisibility(bRifleVisible);
	}
	RifleMesh->SetRelativeLocation(RestLoc + Bob * (1.0f - A * 0.8f) + Recoil + ExtraLoc);
	RifleMesh->SetRelativeRotation(RestRot + BobRot * (1.0f - A) + RecoilRot + Extra);
	UpdateReloadMagazine();
}
