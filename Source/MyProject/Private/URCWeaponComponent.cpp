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
			Body->SetOwnerNoSee(true);
			Body->SetCastHiddenShadow(true);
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

	// Opt-in automated visual verification used by command-line test runs only:
	// after the idle pose settles, make room in the magazine and start the real
	// reload path without requiring keyboard input. Normal game launches are
	// unaffected because the flag must be passed explicitly.
	bViewmodelProbe = FParse::Param(FCommandLine::Get(), TEXT("RCViewmodelProbe"));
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

void URCWeaponComponent::UpdateExternalFPSViewmodel(float DeltaTime, float Speed, bool bSprinting)
{
	if (!bUseExternalFPSViewmodel || !ExternalArmsMesh || !ExternalRifleMesh)
	{
		return;
	}
	const bool bVisible = AimAlpha < 0.6f;
	ExternalArmsMesh->SetVisibility(bVisible);
	ExternalRifleMesh->SetVisibility(bVisible);

	// Shared root motion keeps hands and rifle locked together. The authored
	// clips provide the large-scale movement; recoil remains a small additive
	// camera-space impulse so hit feedback survives animation blending.
	FVector MotionLoc = FVector::ZeroVector;
	FRotator MotionRot = FRotator::ZeroRotator;
	if (SwingLeft > 0.0f)
	{
		const float P = 1.0f - SwingLeft / MeleeSwingTime;
		const float Arc = P < 0.4f ? P / 0.4f : 1.0f - (P - 0.4f) / 0.6f;
		const float Sweep = P < 0.4f ? 55.0f
			: FMath::Lerp(55.0f, -45.0f, (P - 0.4f) / 0.6f);
		MotionRot.Yaw += Sweep;
		MotionRot.Pitch -= Arc * 14.0f;
		MotionLoc.X += Arc * 4.0f;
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

	if (bReloading || IsFireAnimActive())
	{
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
	if (FireCooldown > 0.0f || bReloading)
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
			// Bone dry: hammer click + "empty" line, then the melee fallback.
			if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
			{
				Audio->Play2D(FName(TEXT("sfx_dry")), 1.0f, 0.04f);
				Audio->Play2D(FName(TEXT("vo_empty")), 1.0f, 0.02f);
			}
			TryMeleeSwing();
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

}

void URCWeaponComponent::TryMeleeSwing()
{
	if (SwingLeft > 0.0f || bReloading)
	{
		return;
	}
	SwingLeft = MeleeSwingTime;
	SwingHitApplied = -1.0f; // damage lands mid-swing
}

void URCWeaponComponent::SetAiming(bool bNewAim)
{
	bAiming = bNewAim && !bMeleeOnly;
}

void URCWeaponComponent::AddReserveAmmo(int32 Rounds)
{
	ReserveRounds = FMath::Max(0, ReserveRounds + Rounds);
	bMeleeOnly = (RoundsInMag <= 0 && ReserveRounds <= 0);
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

void URCWeaponComponent::ApplyMeleeDamage()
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
	const float CosLimit = FMath::Cos(FMath::DegreesToRadians(MeleeHalfAngleDeg));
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
		if (Dist > MeleeRangeCm || Dist < 1.0f)
		{
			continue;
		}
		if (FVector::DotProduct(To / Dist, Fwd) < CosLimit)
		{
			continue;
		}
		UGameplayStatics::ApplyDamage(Z, MeleeDamage, Owner->GetInstigatorController(),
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
		UE_LOG(LogRC, Log, TEXT("Weapon melee swing hit %d zombie(s)"), Hits);
	}
}

void URCWeaponComponent::UpdateHudText()
{
	if (GEngine == nullptr)
	{
		return;
	}
	const FString Line = bMeleeOnly || (RoundsInMag <= 0 && ReserveRounds <= 0)
		? FString(TEXT("RIFLE: MELEE ONLY (swing with LMB)"))
		: FString::Printf(TEXT("AMMO %d/%d   Mags left: %d%s"),
			RoundsInMag, MagazineSize, ReserveRounds / FMath::Max(1, MagazineSize),
			bReloading ? TEXT("  [RELOADING]") : TEXT(""));
	GEngine->AddOnScreenDebugMessage(4114, 1.0f,
		(RoundsInMag <= 0 && ReserveRounds <= 0) ? FColor::Red : FColor::Cyan, Line);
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
	if (SwingLeft > 0.0f)
	{
		SwingLeft -= DeltaTime;
		const float Progress = 1.0f - SwingLeft / MeleeSwingTime;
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
	// Melee swing: raise then sweep across.
	if (SwingLeft > 0.0f)
	{
		const float P = 1.0f - SwingLeft / MeleeSwingTime;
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
	const bool bRifleVisible = A < 0.6f;
	RifleMesh->SetVisibility(bRifleVisible);
	if (MagazineMesh)
	{
		MagazineMesh->SetVisibility(bRifleVisible);
	}
	RifleMesh->SetRelativeLocation(RestLoc + Bob * (1.0f - A * 0.8f) + Recoil + ExtraLoc);
	RifleMesh->SetRelativeRotation(RestRot + BobRot * (1.0f - A) + RecoilRot + Extra);
	UpdateReloadMagazine();
}
