// Imported zombie GLB visuals and procedural Mixamo bone posing.
#include "RCZombieCharacter.h"
#include "RCZombieAIController.h"

#include "RC.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimationAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/World.h"
#include "TimerManager.h"

FName ARCZombieCharacter::GetMixamoBoneName(const TCHAR* Suffix)
{
	return FName(FString::Printf(TEXT("mixamorig_%s"), Suffix));
}

void ARCZombieCharacter::ClearImportedZombieVisuals()
{
	for (UPoseableMeshComponent* Visual : ImportedVisualMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->DestroyComponent();
		}
	}
	for (USkeletalMeshComponent* Visual : ImportedAttackMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->DestroyComponent();
		}
	}
	ImportedVisualMeshes.Reset();
	ImportedAttackMeshes.Reset();
	RetargetedAttackAnimation = nullptr;
	RetargetedRunAnimation = nullptr;
	RetargetedIdleAnimation = nullptr;
	bRetargetedAttackActive = false;
	bRetargetedRunActive = false;
	VisualRestLocalTransforms.Reset();
	bImportedVisualsReady = false;
	bImportedVisualIsWolf = false;
}

void ARCZombieCharacter::SetupImportedZombieVisuals()
{
	if (bImportedVisualsReady && VisualConfiguredKind == ZombieKind)
	{
		return;
	}
	ClearImportedZombieVisuals();

	TArray<FString> MeshPaths;
	const TCHAR* AttackAnimationPath = nullptr;
	const TCHAR* RunAnimationPath = nullptr;
	const TCHAR* IdleAnimationPath = nullptr;
	float VisualScale = 1.85f;
	VisualBaseLocation = FVector(0.0f, 0.0f, -88.0f);
	VisualBaseRotation = FRotator::ZeroRotator;
	bImportedVisualIsCrawler = false;
	bImportedVisualIsWolf = false;

	switch (ZombieKind)
	{
	case EZombieKind::Wolf:
		// ManNeko quadruped: rendered directly as a skeletal mesh (no Mixamo
		// poseable layer). Measured bind pose: head bone at +Y, tail at -Y, so
		// yaw -90 aligns the nose to actor +X.
		MeshPaths.Add(TEXT("/Game/RuinedCity/Zombies/Wolf/ManNeko/ManNekoWolf.ManNekoWolf"));
		AttackAnimationPath = TEXT("/Game/RuinedCity/Zombies/Wolf/ManNeko/ManNekoWolfwolf_rig_sniffing.ManNekoWolfwolf_rig_sniffing");
		RunAnimationPath = TEXT("/Game/RuinedCity/Zombies/Wolf/ManNeko/ManNekoWolfwolf_rig_running.ManNekoWolfwolf_rig_running");
		IdleAnimationPath = TEXT("/Game/RuinedCity/Zombies/Wolf/ManNeko/ManNekoWolfwolf_rig_idle.ManNekoWolfwolf_rig_idle");
		VisualScale = 1.25f;
		VisualBaseLocation = FVector(0.0f, 0.0f, -55.0f);
		VisualBaseRotation = FRotator(0.0f, -90.0f, 0.0f);
		bImportedVisualIsWolf = true;
		break;
	case EZombieKind::Runner:
		MeshPaths.Add(TEXT("/Game/RuinedCity/Zombies/SK_Zombie_Crawler/SkeletalMeshes/SK_Zombie_Crawler.SK_Zombie_Crawler"));
		AttackAnimationPath = TEXT("/Game/RuinedCity/Zombies/Retarget/Animations/Runner/RC_UAL2_StandardZombie_Scratch_Runner.RC_UAL2_StandardZombie_Scratch_Runner");
		RunAnimationPath = TEXT("/Game/RuinedCity/Zombies/Retarget/RunAnimations/Runner/RC_skeletonSkeletonRun_Runner.RC_skeletonSkeletonRun_Runner");
		VisualScale = 1.72f;
		bImportedVisualIsCrawler = false;
		break;
	case EZombieKind::Brute:
		MeshPaths.Add(TEXT("/Game/RuinedCity/Zombies/SK_Zombie_Variant/SkeletalMeshes/SK_Zombie_Variant.SK_Zombie_Variant"));
		AttackAnimationPath = TEXT("/Game/RuinedCity/Zombies/Retarget/Animations/Brute/RC_UAL2_StandardZombie_Scratch_Brute.RC_UAL2_StandardZombie_Scratch_Brute");
		RunAnimationPath = TEXT("/Game/RuinedCity/Zombies/Retarget/RunAnimations/Brute/RC_gravekeeperZombieRun_Brute.RC_gravekeeperZombieRun_Brute");
		VisualScale = 1.92f;
		break;
	case EZombieKind::Walker:
	default:
		AttackAnimationPath = TEXT("/Game/RuinedCity/Zombies/Retarget/Animations/Walker/RC_UAL2_StandardZombie_Scratch_Walker.RC_UAL2_StandardZombie_Scratch_Walker");
		RunAnimationPath = TEXT("/Game/RuinedCity/Zombies/Retarget/RunAnimations/Walker/RC_skeleton-zombieZombieRun_Walker.RC_skeleton-zombieZombieRun_Walker");
		for (int32 PartIndex = 0; PartIndex < 8; ++PartIndex)
		{
			MeshPaths.Add(FString::Printf(
				TEXT("/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_%d.tripo_part_%d"),
				PartIndex, PartIndex));
		}
		break;
	}
	VisualBaseScale = FVector(VisualScale);

	TArray<USkeletalMesh*> LoadedMeshes;
	for (const FString& Path : MeshPaths)
	{
		if (USkeletalMesh* MeshAsset = LoadObject<USkeletalMesh>(nullptr, *Path))
		{
			LoadedMeshes.Add(MeshAsset);
		}
		else
		{
			UE_LOG(LogRC, Warning, TEXT("ARCZombieCharacter: imported zombie mesh missing: %s"), *Path);
		}
	}
	if (LoadedMeshes.Num() == 0)
	{
		return;
	}

	for (int32 Index = 0; Index < LoadedMeshes.Num() && !bImportedVisualIsWolf; ++Index)
	{
		const FName ObjectName = MakeUniqueObjectName(this, UPoseableMeshComponent::StaticClass(),
			FName(*FString::Printf(TEXT("ImportedZombieVisual_%d"), Index)));
		UPoseableMeshComponent* Visual = NewObject<UPoseableMeshComponent>(this, ObjectName);
		if (!Visual)
		{
			continue;
		}
		Visual->SetupAttachment(GetCapsuleComponent());
		Visual->SetSkinnedAssetAndUpdate(LoadedMeshes[Index]);
		Visual->SetRelativeLocationAndRotation(VisualBaseLocation, VisualBaseRotation);
		Visual->SetRelativeScale3D(VisualBaseScale);
		Visual->SetCollisionProfileName(FName(TEXT("CharacterMesh")));
		Visual->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Visual->SetGenerateOverlapEvents(false);
		Visual->SetVisibility(true);
		Visual->RegisterComponent();
		Visual->AllocateTransformData();
		ImportedVisualMeshes.Add(Visual);
	}

	RetargetedAttackAnimation = AttackAnimationPath
		? LoadObject<UAnimationAsset>(nullptr, AttackAnimationPath)
		: nullptr;
	RetargetedRunAnimation = RunAnimationPath
		? LoadObject<UAnimationAsset>(nullptr, RunAnimationPath)
		: nullptr;
	RetargetedIdleAnimation = IdleAnimationPath
		? LoadObject<UAnimationAsset>(nullptr, IdleAnimationPath)
		: nullptr;
	for (int32 Index = 0; Index < LoadedMeshes.Num(); ++Index)
	{
		const FName ObjectName = MakeUniqueObjectName(this, USkeletalMeshComponent::StaticClass(),
			FName(*FString::Printf(TEXT("ImportedZombieAttackVisual_%d"), Index)));
		USkeletalMeshComponent* AttackVisual = NewObject<USkeletalMeshComponent>(this, ObjectName);
		if (!AttackVisual)
		{
			continue;
		}
		AttackVisual->SetupAttachment(GetCapsuleComponent());
		AttackVisual->SetSkinnedAssetAndUpdate(LoadedMeshes[Index]);
		AttackVisual->SetRelativeLocationAndRotation(VisualBaseLocation, VisualBaseRotation);
		AttackVisual->SetRelativeScale3D(VisualBaseScale);
		AttackVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AttackVisual->SetGenerateOverlapEvents(false);
		AttackVisual->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		AttackVisual->bEnableUpdateRateOptimizations = false;
		AttackVisual->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		// Wolf renders through this component directly; the humanoid kinds keep
		// it hidden as the pose driver for their poseable meshes.
		AttackVisual->SetVisibility(bImportedVisualIsWolf);
		AttackVisual->SetHiddenInGame(!bImportedVisualIsWolf);
		AttackVisual->RegisterComponent();
		ImportedAttackMeshes.Add(AttackVisual);
	}
	if (RetargetedAttackAnimation == nullptr || RetargetedRunAnimation == nullptr || ImportedAttackMeshes.Num() == 0)
	{
		UE_LOG(LogRC, Warning, TEXT("ARCZombieCharacter: retargeted animation unavailable (kind %d, components %d, attack=%d, run=%d)."),
			static_cast<int32>(ZombieKind), ImportedAttackMeshes.Num(),
			RetargetedAttackAnimation != nullptr ? 1 : 0, RetargetedRunAnimation != nullptr ? 1 : 0);
	}

	if (!bImportedVisualIsWolf && ImportedVisualMeshes.Num() == 0)
	{
		return;
	}

	if (USkeletalMeshComponent* Body = GetMesh())
	{
		Body->SetVisibility(false, true);
		Body->SetHiddenInGame(true);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	UPoseableMeshComponent* FirstVisual = bImportedVisualIsWolf ? nullptr : ImportedVisualMeshes[0];
	static const TCHAR* BoneSuffixes[] = {
		TEXT("Spine1"), TEXT("Spine2"), TEXT("Neck"), TEXT("Head"),
		TEXT("LeftShoulder"), TEXT("RightShoulder"),
		TEXT("LeftArm"), TEXT("RightArm"), TEXT("LeftForeArm"), TEXT("RightForeArm"),
		TEXT("LeftHand"), TEXT("RightHand"), TEXT("LeftUpLeg"), TEXT("RightUpLeg"),
		TEXT("LeftLeg"), TEXT("RightLeg"), TEXT("LeftFoot"), TEXT("RightFoot")
	};
	if (FirstVisual)
	{
		for (const TCHAR* Suffix : BoneSuffixes)
		{
			const FName BoneName = GetMixamoBoneName(Suffix);
			const int32 BoneIndex = FirstVisual->GetBoneIndex(BoneName);
			if (BoneIndex != INDEX_NONE && FirstVisual->BoneSpaceTransforms.IsValidIndex(BoneIndex))
			{
				VisualRestLocalTransforms.Add(BoneName, FirstVisual->BoneSpaceTransforms[BoneIndex]);
			}
			else
			{
				UE_LOG(LogRC, Verbose, TEXT("ARCZombieCharacter: visual bone missing: %s"), *BoneName.ToString());
			}
		}
	}

	VisualConfiguredKind = ZombieKind;
	bImportedVisualsReady = true;
	VisualPhase = FMath::FRandRange(0.0f, PI * 2.0f);
	VisualGestureSeed = FMath::FRandRange(0.0f, 100.0f);
	VisualGestureSide = FMath::RandBool() ? 1 : -1;
	DeathVisualTimer = 0.0f;
	UE_LOG(LogRC, Log, TEXT("ARCZombieCharacter: imported zombie visuals active (%d component(s), kind %d, %d tracked bones)."),
		ImportedVisualMeshes.Num(), static_cast<int32>(ZombieKind), VisualRestLocalTransforms.Num());
}

FTransform ARCZombieCharacter::GetVisualBoneComponentTransform(UPoseableMeshComponent* Visual, int32 BoneIndex) const
{
	if (!Visual || !Visual->GetSkinnedAsset() || BoneIndex < 0 || !Visual->BoneSpaceTransforms.IsValidIndex(BoneIndex))
	{
		return FTransform::Identity;
	}
	const FReferenceSkeleton& RefSkeleton = Visual->GetSkinnedAsset()->GetRefSkeleton();
	const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
	const FTransform& LocalTransform = Visual->BoneSpaceTransforms[BoneIndex];
	if (ParentIndex == INDEX_NONE)
	{
		return LocalTransform;
	}
	return LocalTransform * GetVisualBoneComponentTransform(Visual, ParentIndex);
}

void ARCZombieCharacter::ResetVisualBonesToRest(UPoseableMeshComponent* Visual)
{
	if (!Visual)
	{
		return;
	}
	for (const TPair<FName, FTransform>& Pair : VisualRestLocalTransforms)
	{
		const int32 BoneIndex = Visual->GetBoneIndex(Pair.Key);
		if (BoneIndex != INDEX_NONE && Visual->BoneSpaceTransforms.IsValidIndex(BoneIndex))
		{
			Visual->BoneSpaceTransforms[BoneIndex] = Pair.Value;
		}
	}
}

void ARCZombieCharacter::ApplyVisualBoneRotation(UPoseableMeshComponent* Visual, FName BoneName,
	float RotX, float RotY, float RotZ)
{
	if (!Visual || !Visual->GetSkinnedAsset())
	{
		return;
	}
	const int32 BoneIndex = Visual->GetBoneIndex(BoneName);
	if (BoneIndex == INDEX_NONE || !Visual->BoneSpaceTransforms.IsValidIndex(BoneIndex))
	{
		return;
	}
	const FTransform* RestTransform = VisualRestLocalTransforms.Find(BoneName);
	if (!RestTransform)
	{
		return;
	}

	const FReferenceSkeleton& RefSkeleton = Visual->GetSkinnedAsset()->GetRefSkeleton();
	const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
	FTransform ParentComponentTransform = FTransform::Identity;
	if (ParentIndex != INDEX_NONE)
	{
		ParentComponentTransform = GetVisualBoneComponentTransform(Visual, ParentIndex);
	}
	const FTransform ParentWorldTransform = ParentComponentTransform * Visual->GetComponentTransform();
	const FQuat ParentWorldQ = ParentWorldTransform.GetRotation();
	const FQuat RootWorldQ = Visual->GetComponentTransform().GetRotation();
	const FQuat InvParentQ = ParentWorldQ.Inverse();

	// RotX/RotY/RotZ are authored in the source HTML/Three.js coordinate axes.
	// The city conversion maps HTML X(east) -> UE Y, HTML Y(up) -> UE Z, and
	// HTML Z(south) -> UE X. Applying the source axes directly as UE X/Y/Z was
	// what reversed and twisted the zombie arms; convert each world axis first.
	const FVector UeAxisX = FVector(0.0f, 1.0f, 0.0f); // source HTML X in UE coordinates
	const FVector UeAxisY = FVector(0.0f, 0.0f, 1.0f); // source HTML Y in UE coordinates
	const FVector UeAxisZ = FVector(1.0f, 0.0f, 0.0f); // source HTML Z in UE coordinates
	const FVector LocalX = InvParentQ.RotateVector(RootWorldQ.RotateVector(UeAxisX)).GetUnsafeNormal();
	const FVector LocalY = InvParentQ.RotateVector(RootWorldQ.RotateVector(UeAxisY)).GetUnsafeNormal();
	const FVector LocalZ = InvParentQ.RotateVector(RootWorldQ.RotateVector(UeAxisZ)).GetUnsafeNormal();
	const FQuat NewLocalQ = (FQuat(LocalX, RotX) * FQuat(LocalY, RotY) * FQuat(LocalZ, RotZ) * RestTransform->GetRotation()).GetNormalized();
	Visual->BoneSpaceTransforms[BoneIndex].SetRotation(NewLocalQ);
}

void ARCZombieCharacter::ApplyVisualBoneComponentDelta(UPoseableMeshComponent* Visual, FName BoneName, const FQuat& DeltaComponentQ)
{
	if (!Visual || !Visual->GetSkinnedAsset() || DeltaComponentQ.IsIdentity())
	{
		return;
	}
	const int32 BoneIndex = Visual->GetBoneIndex(BoneName);
	if (BoneIndex == INDEX_NONE || !Visual->BoneSpaceTransforms.IsValidIndex(BoneIndex))
	{
		return;
	}
	const FReferenceSkeleton& RefSkeleton = Visual->GetSkinnedAsset()->GetRefSkeleton();
	const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
	FTransform ParentComponentTransform = FTransform::Identity;
	if (ParentIndex != INDEX_NONE)
	{
		ParentComponentTransform = GetVisualBoneComponentTransform(Visual, ParentIndex);
	}
	const FTransform CurrentComponentTransform = GetVisualBoneComponentTransform(Visual, BoneIndex);
	const FQuat ParentQ = ParentComponentTransform.GetRotation();
	const FQuat CurrentQ = CurrentComponentTransform.GetRotation();
	const FQuat DesiredComponentQ = (DeltaComponentQ * CurrentQ).GetNormalized();
	const FQuat DesiredLocalQ = (ParentQ.Inverse() * DesiredComponentQ).GetNormalized();
	Visual->BoneSpaceTransforms[BoneIndex].SetRotation(DesiredLocalQ);
}

bool ARCZombieCharacter::GetVisualBoneChainDirection(UPoseableMeshComponent* Visual, FName BoneName, FName ChildBoneName, FVector& OutDirection) const
{
	OutDirection = FVector::ZeroVector;
	if (!Visual)
	{
		return false;
	}
	const int32 BoneIndex = Visual->GetBoneIndex(BoneName);
	const int32 ChildIndex = Visual->GetBoneIndex(ChildBoneName);
	if (BoneIndex == INDEX_NONE || ChildIndex == INDEX_NONE ||
		!Visual->BoneSpaceTransforms.IsValidIndex(BoneIndex) || !Visual->BoneSpaceTransforms.IsValidIndex(ChildIndex))
	{
		return false;
	}
	const FVector BonePos = GetVisualBoneComponentTransform(Visual, BoneIndex).GetLocation();
	const FVector ChildPos = GetVisualBoneComponentTransform(Visual, ChildIndex).GetLocation();
	OutDirection = ChildPos - BonePos;
	return OutDirection.Normalize();
}

bool ARCZombieCharacter::AimVisualBoneChain(UPoseableMeshComponent* Visual, FName BoneName, FName ChildBoneName,
	const FVector& DesiredComponentDirection, float Strength)
{
	FVector CurrentDirection;
	FVector DesiredDirection = DesiredComponentDirection;
	if (!GetVisualBoneChainDirection(Visual, BoneName, ChildBoneName, CurrentDirection) || !DesiredDirection.Normalize())
	{
		return false;
	}
	const FQuat AlignQ = FQuat::FindBetweenNormals(CurrentDirection, DesiredDirection);
	const FQuat DeltaQ = FQuat::Slerp(FQuat::Identity, AlignQ, FMath::Clamp(Strength, 0.0f, 1.0f)).GetNormalized();
	ApplyVisualBoneComponentDelta(Visual, BoneName, DeltaQ);
	return true;
}

void ARCZombieCharacter::StartRetargetedAttackVisuals()
{
	if (bImportedVisualIsWolf)
	{
		// The wolf update block selects the attack clip itself on the same
		// always-visible skeletal component.
		return;
	}
	if (bRetargetedRunActive)
	{
		StopRetargetedRunVisuals();
	}
	bRetargetedAttackActive = RetargetedAttackAnimation != nullptr && ImportedAttackMeshes.Num() > 0;
	if (!bRetargetedAttackActive)
	{
		return;
	}
	for (UPoseableMeshComponent* Visual : ImportedVisualMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->SetVisibility(false);
			Visual->SetHiddenInGame(true);
		}
	}
	for (USkeletalMeshComponent* Visual : ImportedAttackMeshes)
	{
		if (!IsValid(Visual))
		{
			continue;
		}
		Visual->SetVisibility(true);
		Visual->SetHiddenInGame(false);
		Visual->PlayAnimation(RetargetedAttackAnimation, false);
		Visual->SetPosition(0.0f, false);
		Visual->SetPlayRate(1.5f);
	}
	UE_LOG(LogRC, Log, TEXT("ZombieAttackAnim: started kind=%d components=%d playing=%d"),
		static_cast<int32>(ZombieKind), ImportedAttackMeshes.Num(),
		IsValid(ImportedAttackMeshes[0]) && ImportedAttackMeshes[0]->IsPlaying() ? 1 : 0);
}

void ARCZombieCharacter::StopRetargetedAttackVisuals()
{
	bRetargetedAttackActive = false;
	if (bImportedVisualIsWolf)
	{
		return; // Stay visible; the update block resumes run/idle next tick.
	}
	for (USkeletalMeshComponent* Visual : ImportedAttackMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->Stop();
			Visual->SetVisibility(false);
			Visual->SetHiddenInGame(true);
		}
	}
	for (UPoseableMeshComponent* Visual : ImportedVisualMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->SetVisibility(true);
			Visual->SetHiddenInGame(false);
		}
	}
}

void ARCZombieCharacter::StartRetargetedRunVisuals()
{
	if (bImportedVisualIsWolf)
	{
		return; // Wolf anims are driven by the dedicated quadruped block.
	}
	if (bRetargetedAttackActive || bRetargetedRunActive || bDead)
	{
		return;
	}
	bRetargetedRunActive = RetargetedRunAnimation != nullptr && ImportedAttackMeshes.Num() > 0;
	if (!bRetargetedRunActive)
	{
		return;
	}
	for (UPoseableMeshComponent* Visual : ImportedVisualMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->SetVisibility(true);
			Visual->SetHiddenInGame(false);
		}
	}
	for (USkeletalMeshComponent* Visual : ImportedAttackMeshes)
	{
		if (!IsValid(Visual))
		{
			continue;
		}
		Visual->SetVisibility(false);
		Visual->SetHiddenInGame(true);
		Visual->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Visual->PlayAnimation(RetargetedRunAnimation, true);
		Visual->SetPosition(0.0f, false);
		Visual->SetPlayRate(CurrentGait == ERCZombieGait::Chase ? 1.35f : 1.05f);
	}
	UE_LOG(LogRC, Log, TEXT("ZombieRunAnim: started kind=%d components=%d playing=%d"),
		static_cast<int32>(ZombieKind), ImportedAttackMeshes.Num(),
		IsValid(ImportedAttackMeshes[0]) && ImportedAttackMeshes[0]->IsPlaying() ? 1 : 0);
}

void ARCZombieCharacter::StopRetargetedRunVisuals()
{
	if (bImportedVisualIsWolf)
	{
		bRetargetedRunActive = false;
		return; // Stay visible; the update block resumes idle next tick.
	}
	if (!bRetargetedRunActive)
	{
		return;
	}
	bRetargetedRunActive = false;
	for (USkeletalMeshComponent* Visual : ImportedAttackMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->Stop();
			Visual->SetVisibility(false);
			Visual->SetHiddenInGame(true);
		}
	}
	for (UPoseableMeshComponent* Visual : ImportedVisualMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->SetVisibility(true);
			Visual->SetHiddenInGame(false);
		}
	}
}

void ARCZombieCharacter::SettleCorpse()
{
	// A settled corpse is static geometry for the rest of its life: no Tick, no
	// animation work, no vocal/gameplay logic. The pose stays exactly as the
	// last collapse frame left it (poseable snapshots are never re-evaluated).
	bCorpseSettled = true;
	SetActorTickEnabled(false);
	SetActorEnableCollision(false);
}

void ARCZombieCharacter::ApplyCorpsePose(UPoseableMeshComponent* Visual, const FVector& ComponentForward,
	const FVector& ComponentUp, const FVector& LeftSide, float Alpha)
{
	// Procedural collapse pose. There is no death clip for the humanoid zombies
	// (the retargeted/source sets ship run/idle/scratch only), so the corpse is
	// authored here in the same way locomotion is: bones posed in component
	// space from the skeleton's own rest anatomy.
	//
	// Key point -- what this replaces: the old death branch called
	// ResetVisualBonesToRest (a T-pose, arms straight out horizontally) and then
	// rotated the whole component by +88 deg Pitch WITHOUT the mesh's forward
	// yaw correction. Rotating a T-posed body about the wrong axis + component
	// space left both arms pointing straight UP out of the ground. Here the
	// limbs are explicitly aimed DOWN/along the floor and the fall rotation uses
	// the corrected forward axis, so the collapse reads as a body falling over.
	const float Ease = 1.0f - FMath::Pow(1.0f - FMath::Clamp(Alpha, 0.0f, 1.0f), 3.0f);
	const FVector Down = -ComponentUp;
	// The body tips forward (face down) or backward (onto its back); the side
	// offset gives the crumple a little asymmetry so it never looks symmetrical.
	const FVector FallDir = (bCorpseFallsForward ? ComponentForward : -ComponentForward);
	const FVector SideDir = LeftSide * CorpseFallSide;

	// Arms hang down and slightly out, then relax flat along the floor as the
	// body lands. Never upward: the targets always have a negative up component.
	const float ArmDown = FMath::Lerp(0.55f, 0.92f, Ease);
	const FVector LArmDir = (Down * ArmDown + SideDir * 0.38f + FallDir * (0.30f * Ease)).GetSafeNormal();
	const FVector RArmDir = (Down * ArmDown - SideDir * 0.38f + FallDir * (0.30f * Ease)).GetSafeNormal();
	if (LArmDir.IsNearlyZero() || RArmDir.IsNearlyZero())
	{
		return;
	}

	const FName LArmBone = GetMixamoBoneName(TEXT("LeftArm"));
	const FName RArmBone = GetMixamoBoneName(TEXT("RightArm"));
	const FName LForeBone = GetMixamoBoneName(TEXT("LeftForeArm"));
	const FName RForeBone = GetMixamoBoneName(TEXT("RightForeArm"));
	const FName LHandBone = GetMixamoBoneName(TEXT("LeftHand"));
	const FName RHandBone = GetMixamoBoneName(TEXT("RightHand"));
	const FName LUpLeg = GetMixamoBoneName(TEXT("LeftUpLeg"));
	const FName RUpLeg = GetMixamoBoneName(TEXT("RightUpLeg"));
	const FName LKnee = GetMixamoBoneName(TEXT("LeftLeg"));
	const FName RKnee = GetMixamoBoneName(TEXT("RightLeg"));
	const FName LFoot = GetMixamoBoneName(TEXT("LeftFoot"));
	const FName RFoot = GetMixamoBoneName(TEXT("RightFoot"));
	const FName Spine = GetMixamoBoneName(TEXT("Spine1"));
	const FName Neck = GetMixamoBoneName(TEXT("Neck"));
	const FName Head = GetMixamoBoneName(TEXT("Head"));

	// Limbs first (children before parents reads fine: the aim helper solves in
	// component space, so order only matters between chained bones).
	AimVisualBoneChain(Visual, LUpLeg, LKnee, (Down * 0.94f + SideDir * 0.14f).GetSafeNormal(), 0.95f);
	AimVisualBoneChain(Visual, RUpLeg, RKnee, (Down * 0.94f - SideDir * 0.14f).GetSafeNormal(), 0.95f);
	AimVisualBoneChain(Visual, LKnee, LFoot, (Down * 0.90f + SideDir * 0.22f).GetSafeNormal(), 0.90f);
	AimVisualBoneChain(Visual, RKnee, RFoot, (Down * 0.90f - SideDir * 0.22f).GetSafeNormal(), 0.90f);
	AimVisualBoneChain(Visual, LArmBone, LForeBone, LArmDir, 0.95f);
	AimVisualBoneChain(Visual, RArmBone, RForeBone, RArmDir, 0.95f);
	AimVisualBoneChain(Visual, LForeBone, LHandBone, (Down * 0.80f + SideDir * 0.55f).GetSafeNormal(), 0.90f);
	AimVisualBoneChain(Visual, RForeBone, RHandBone, (Down * 0.80f - SideDir * 0.55f).GetSafeNormal(), 0.90f);

	// Torso slumps toward the floor, head lolls with it instead of staying up.
	ApplyVisualBoneRotation(Visual, Spine, 0.44f * Ease, 0.10f * Ease * CorpseFallSide, 0.0f);
	ApplyVisualBoneRotation(Visual, Neck, 0.42f * Ease, 0.12f * Ease * CorpseFallSide, 0.0f);
	ApplyVisualBoneRotation(Visual, Head, 0.52f * Ease, 0.20f * Ease * CorpseFallSide, 0.0f);
}

void ARCZombieCharacter::UpdateImportedZombieVisual(float DeltaSeconds)
{
	if (!bImportedVisualsReady)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float TimeSeconds = World->GetTimeSeconds();
	const bool bMoving = GetVelocity().Size2D() > 5.0f && !bDead;
	const bool bChase = CurrentGait == ERCZombieGait::Chase;

	if (bImportedVisualIsWolf)
	{
		// Quadruped: one always-visible skeletal component, state-driven clips.
		USkeletalMeshComponent* WolfMesh =
			(ImportedAttackMeshes.Num() > 0 && IsValid(ImportedAttackMeshes[0]))
				? ImportedAttackMeshes[0] : nullptr;
		if (!WolfMesh || bDead)
		{
			// Death is handled in Die(): physics ragdoll when the mesh has a
			// physics asset, else the ground-settle in Die(). Either way the wolf
			// must also reach the settled/cheap state so it stops ticking.
			// (DeathVisualTimer is advanced here because the wolf block returns
			// before the shared increment below.)
			if (bDead && !bCorpseSettled)
			{
				DeathVisualTimer += DeltaSeconds;
				if (DeathVisualTimer >= FMath::Max(0.05f, CorpseCollapseTime))
				{
					SettleCorpse();
				}
			}
			return;
		}
		UAnimationAsset* Desired = RetargetedIdleAnimation;
		bool bLoopDesired = true;
		float DesiredRate = 1.0f;
		if (bIsAttacking && RetargetedAttackAnimation)
		{
			// Sniff/lunge clip doubles as the bite attack at melee range.
			Desired = RetargetedAttackAnimation;
			bLoopDesired = false;
			DesiredRate = 1.8f;
		}
		else if (bMoving && RetargetedRunAnimation)
		{
			Desired = RetargetedRunAnimation;
			DesiredRate = bChase ? 1.75f
				: (CurrentGait == ERCZombieGait::Investigate ? 1.15f : 0.85f);
		}
		UAnimSingleNodeInstance* NodeInst = WolfMesh->GetSingleNodeInstance();
		if (Desired && (!NodeInst || NodeInst->GetCurrentAsset() != Desired))
		{
			WolfMesh->PlayAnimation(Desired, bLoopDesired);
			WolfMesh->SetPosition(0.0f, false);
		}
		WolfMesh->SetPlayRate(DesiredRate);
		static bool bLoggedWolfProbe = false;
		if (!bLoggedWolfProbe)
		{
			UE_LOG(LogRC, Log, TEXT("WolfAnim: ready run=%d idle=%d attack=%d playing=%d"),
				RetargetedRunAnimation != nullptr ? 1 : 0,
				RetargetedIdleAnimation != nullptr ? 1 : 0,
				RetargetedAttackAnimation != nullptr ? 1 : 0,
				WolfMesh->IsPlaying() ? 1 : 0);
			bLoggedWolfProbe = true;
		}
		return;
	}

	if (bMoving && !bIsAttacking)
	{
		StartRetargetedRunVisuals();
	}
	else if (bRetargetedRunActive)
	{
		StopRetargetedRunVisuals();
	}
	AActor* FocusTarget = nullptr;
	if (const ARCZombieAIController* AI = Cast<ARCZombieAIController>(GetController()))
	{
		FocusTarget = AI->GetTargetActor();
	}
	if (!bDead)
	{
		if (bMoving)
		{
			const float SpeedMps = FMath::Max(0.1f, GetVelocity().Size2D() / 100.0f);
			VisualPhase += DeltaSeconds * SpeedMps * (bChase ? 2.1f : 1.8f);
		}
		else
		{
			VisualPhase += DeltaSeconds * 1.8f;
		}
	}
	else
	{
		DeathVisualTimer += DeltaSeconds;
	}

	const bool bWindup = bIsAttacking && World->GetTimerManager().IsTimerActive(AttackWindupHandle);
	const float SinceStrike = TimeSeconds - LastAttackTime;
	const bool bStrike = bIsAttacking && !bWindup && SinceStrike >= 0.0f && SinceStrike <= 0.35f;
	const bool bAttackRecover = bIsAttacking && World->GetTimerManager().IsTimerActive(AttackRecoverHandle);
	const float Strike = bStrike ? FMath::Sin(FMath::Clamp(SinceStrike / 0.35f, 0.0f, 1.0f) * PI) : 0.0f;

	const FName Spine = GetMixamoBoneName(TEXT("Spine1"));
	const FName Chest = GetMixamoBoneName(TEXT("Spine2"));
	const FName Neck = GetMixamoBoneName(TEXT("Neck"));
	const FName Head = GetMixamoBoneName(TEXT("Head"));
	const FName Hips = GetMixamoBoneName(TEXT("Hips"));
	const FName LShoulder = GetMixamoBoneName(TEXT("LeftShoulder"));
	const FName RShoulder = GetMixamoBoneName(TEXT("RightShoulder"));
	const FName LArm = GetMixamoBoneName(TEXT("LeftArm"));
	const FName RArm = GetMixamoBoneName(TEXT("RightArm"));
	const FName LFore = GetMixamoBoneName(TEXT("LeftForeArm"));
	const FName RFore = GetMixamoBoneName(TEXT("RightForeArm"));
	const FName LHand = GetMixamoBoneName(TEXT("LeftHand"));
	const FName RHand = GetMixamoBoneName(TEXT("RightHand"));
	const FName LUpLeg = GetMixamoBoneName(TEXT("LeftUpLeg"));
	const FName RUpLeg = GetMixamoBoneName(TEXT("RightUpLeg"));
	const FName LKnee = GetMixamoBoneName(TEXT("LeftLeg"));
	const FName RKnee = GetMixamoBoneName(TEXT("RightLeg"));
	const FName LFoot = GetMixamoBoneName(TEXT("LeftFoot"));
	const FName RFoot = GetMixamoBoneName(TEXT("RightFoot"));

	for (int32 VisualIndex = 0; VisualIndex < ImportedVisualMeshes.Num(); ++VisualIndex)
	{
		UPoseableMeshComponent* Visual = ImportedVisualMeshes[VisualIndex];
		if (!IsValid(Visual))
		{
			continue;
		}
		if (bRetargetedRunActive && ImportedAttackMeshes.IsValidIndex(VisualIndex) && IsValid(ImportedAttackMeshes[VisualIndex]))
		{
			Visual->CopyPoseFromSkeletalComponent(ImportedAttackMeshes[VisualIndex]);
		}
		else
		{
			ResetVisualBonesToRest(Visual);
		}
		// Measure the skeleton's own T-pose anatomy before procedural edits.
		// Mixamo's left-arm chain direction is anatomical left; in UE's body
		// basis, up x left = the imported mesh's rendered front. The GLB mirrors bone-name handedness.
		FVector RestLeftArmDir;
		FVector LeftSide = FVector(0.0f, 1.0f, 0.0f);
		FVector ComponentForward = FVector(1.0f, 0.0f, 0.0f);
		const FVector ComponentUp = FVector(0.0f, 0.0f, 1.0f);
		float MeshForwardYawCorrectionDeg = 0.0f;
		if (GetVisualBoneChainDirection(Visual, LArm, LFore, RestLeftArmDir))
		{
			LeftSide = RestLeftArmDir;
			LeftSide.Z = 0.0f;
			if (LeftSide.Normalize())
			{
				ComponentForward = FVector::CrossProduct(ComponentUp, LeftSide).GetUnsafeNormal();
					MeshForwardYawCorrectionDeg = -FMath::RadiansToDegrees(FMath::Atan2(ComponentForward.Y, ComponentForward.X));
			}
		}
		if (!bDead)
		{
			const float Seed = VisualGestureSeed;
			if (bImportedVisualIsCrawler)
			{
				const float CrawlSpeed = bMoving ? (bChase ? 1.0f : 0.62f) : 0.28f;
				const float CL = FMath::Sin(VisualPhase * (bMoving ? 1.45f : 0.9f));
				const float CR = FMath::Sin(VisualPhase * (bMoving ? 1.45f : 0.9f) + PI);
				ApplyVisualBoneRotation(Visual, Spine, -0.15f, CL * (bMoving ? 0.14f : 0.08f), 0.0f);
				ApplyVisualBoneRotation(Visual, Head, -0.98f, FMath::Sin(TimeSeconds * 2.4f + Seed) * 0.14f, CL * 0.08f);
				if (bMoving)
				{
					ApplyVisualBoneRotation(Visual, LArm, -1.38f + CL * 0.52f * CrawlSpeed, 0.08f, -1.16f);
					ApplyVisualBoneRotation(Visual, RArm, -1.38f + CR * 0.52f * CrawlSpeed, -0.08f, 1.16f);
					ApplyVisualBoneRotation(Visual, LFore, -0.22f + FMath::Max(0.0f, -CL) * 0.28f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RFore, -0.22f + FMath::Max(0.0f, -CR) * 0.28f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, LUpLeg, CR * 0.55f * CrawlSpeed, 0.0f, -0.18f);
					ApplyVisualBoneRotation(Visual, RUpLeg, CL * 0.55f * CrawlSpeed, 0.0f, 0.18f);
					ApplyVisualBoneRotation(Visual, LKnee, FMath::Max(0.0f, CL) * 0.45f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RKnee, FMath::Max(0.0f, CR) * 0.45f, 0.0f, 0.0f);
				}
				else
				{
					ApplyVisualBoneRotation(Visual, LArm, -1.28f + CL * 0.16f, 0.08f, -1.16f);
					ApplyVisualBoneRotation(Visual, RArm, -1.28f + CR * 0.16f, -0.08f, 1.16f);
					ApplyVisualBoneRotation(Visual, LFore, -0.18f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RFore, -0.18f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, LUpLeg, 0.12f * CL, 0.0f, -0.18f);
					ApplyVisualBoneRotation(Visual, RUpLeg, 0.12f * CR, 0.0f, 0.18f);
					ApplyVisualBoneRotation(Visual, LKnee, 0.35f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RKnee, 0.35f, 0.0f, 0.0f);
				}
				if (bStrike)
				{
					ApplyVisualBoneRotation(Visual, LArm, -1.95f - Strike * 0.55f, 0.15f, -1.12f);
					ApplyVisualBoneRotation(Visual, RArm, -1.95f - Strike * 0.55f, -0.15f, 1.12f);
					ApplyVisualBoneRotation(Visual, Spine, -0.25f + Strike * 0.25f, 0.0f, 0.0f);
				}
				
				ApplyVisualBoneRotation(Visual, LHand, 0.35f + CL * 0.12f, 0.0f, 0.0f);
				ApplyVisualBoneRotation(Visual, RHand, 0.35f + CR * 0.12f, 0.0f, 0.0f);
				const float BobCm = bMoving ? (FMath::Abs(CL) * 2.5f) : (FMath::Sin(TimeSeconds * 2.2f + Seed) * 1.0f);
				FRotator CrawlRotation = VisualBaseRotation;
				const int32 CrawlHeadIndex = Visual->GetBoneIndex(Head);
				const int32 CrawlHipsIndex = Visual->GetBoneIndex(Hips);
				if (CrawlHeadIndex != INDEX_NONE && CrawlHipsIndex != INDEX_NONE)
				{
					// Prone-crawl basis: hips->head becomes actor +X (head leads),
					// while the model's anatomical front becomes -Z (belly down).
					FVector SourceHeadAxis =
						GetVisualBoneComponentTransform(Visual, CrawlHeadIndex).GetLocation() -
						GetVisualBoneComponentTransform(Visual, CrawlHipsIndex).GetLocation();
					FVector SourceBellyAxis = ComponentForward;
					if (SourceHeadAxis.Normalize() && SourceBellyAxis.Normalize())
					{
						SourceBellyAxis = (SourceBellyAxis - SourceHeadAxis * FVector::DotProduct(SourceBellyAxis, SourceHeadAxis)).GetUnsafeNormal();
						const FVector DesiredHeadAxis = FVector::ForwardVector;
						const FVector DesiredBellyAxis = -FVector::UpVector;
						FQuat CrawlQ = FQuat::FindBetweenNormals(SourceHeadAxis, DesiredHeadAxis);
						FVector RotatedBellyAxis = CrawlQ.RotateVector(SourceBellyAxis);
						RotatedBellyAxis = (RotatedBellyAxis - DesiredHeadAxis * FVector::DotProduct(RotatedBellyAxis, DesiredHeadAxis)).GetUnsafeNormal();
						const float BellyTwist = FMath::Atan2(
							FVector::DotProduct(FVector::CrossProduct(RotatedBellyAxis, DesiredBellyAxis), DesiredHeadAxis),
							FVector::DotProduct(RotatedBellyAxis, DesiredBellyAxis));
						CrawlQ = (FQuat(DesiredHeadAxis, BellyTwist) * CrawlQ).GetNormalized();
						CrawlRotation = CrawlQ.Rotator();
					}
				}
				else
				{
					CrawlRotation.Yaw += MeshForwardYawCorrectionDeg;
				}
				Visual->SetRelativeLocation(VisualBaseLocation + FVector(0.0f, 0.0f, BobCm));
				Visual->SetRelativeRotation(CrawlRotation);
			}
			else
			{
				const float Breath = FMath::Sin(TimeSeconds * 2.1f + Seed);
				const bool bAuthoredRunPose = bRetargetedRunActive && bMoving;
				if (bAuthoredRunPose)
				{
					const float LReach = FMath::Max(0.0f, FMath::Sin(VisualPhase * 1.12f + Seed));
					const float RReach = FMath::Max(0.0f, FMath::Sin(VisualPhase * 1.12f + PI + Seed * 0.7f));
					const float BodyLurch = FMath::Sin(VisualPhase * 0.55f + Seed);
					ApplyVisualBoneComponentDelta(Visual, Spine,
						(FQuat(LeftSide, bChase ? 0.24f : 0.12f) * FQuat(ComponentForward, BodyLurch * 0.07f)).GetNormalized());
					ApplyVisualBoneComponentDelta(Visual, Chest,
						(FQuat(LeftSide, bChase ? 0.18f : 0.08f) * FQuat(ComponentForward, -BodyLurch * 0.05f)).GetNormalized());
					if (bChase && FocusTarget)
					{
						const int32 HeadIndex = Visual->GetBoneIndex(Head);
						if (HeadIndex != INDEX_NONE)
						{
							const FTransform HeadWorld = GetVisualBoneComponentTransform(Visual, HeadIndex) * Visual->GetComponentTransform();
							FVector ToTarget = FocusTarget->GetActorLocation() - HeadWorld.GetLocation();
							ToTarget.Z = 0.0f;
							if (ToTarget.SizeSquared() > 1.0f)
							{
								const float ResidualYawDeg = FRotator::NormalizeAxis(ToTarget.Rotation().Yaw - GetActorRotation().Yaw);
								const float ResidualYawRad = FMath::DegreesToRadians(FMath::Clamp(ResidualYawDeg, -55.0f, 55.0f));
								ApplyVisualBoneComponentDelta(Visual, Neck, FQuat(ComponentUp, ResidualYawRad * 0.35f));
								ApplyVisualBoneComponentDelta(Visual, Head, FQuat(ComponentUp, ResidualYawRad * 0.65f));
							}
						}
					}
					const float LShoulderPush = 0.72f + LReach * 0.42f;
					const float RShoulderPush = 0.72f + RReach * 0.42f;
					const float LHandReach = 0.95f + LReach * 0.35f;
					const float RHandReach = 0.95f + RReach * 0.35f;
					AimVisualBoneChain(Visual, LShoulder, LArm,
						(ComponentForward * LShoulderPush - ComponentUp * (0.30f - LReach * 0.12f) + LeftSide * (0.18f + LReach * 0.10f)).GetUnsafeNormal(), 0.78f);
					AimVisualBoneChain(Visual, RShoulder, RArm,
						(ComponentForward * RShoulderPush - ComponentUp * (0.30f - RReach * 0.12f) - LeftSide * (0.18f + RReach * 0.10f)).GetUnsafeNormal(), 0.78f);
					AimVisualBoneChain(Visual, LArm, LFore,
						(ComponentForward * LHandReach - ComponentUp * (0.18f - LReach * 0.08f) + LeftSide * (0.10f - LReach * 0.06f)).GetUnsafeNormal(), 0.82f);
					AimVisualBoneChain(Visual, RArm, RFore,
						(ComponentForward * RHandReach - ComponentUp * (0.18f - RReach * 0.08f) - LeftSide * (0.10f - RReach * 0.06f)).GetUnsafeNormal(), 0.82f);
					AimVisualBoneChain(Visual, LFore, LHand,
						(ComponentForward * (LHandReach + 0.12f) - ComponentUp * 0.10f - LeftSide * LReach * 0.08f).GetUnsafeNormal(), 0.72f);
					AimVisualBoneChain(Visual, RFore, RHand,
						(ComponentForward * (RHandReach + 0.12f) - ComponentUp * 0.10f + LeftSide * RReach * 0.08f).GetUnsafeNormal(), 0.72f);
				}
				else if (bMoving)
				{
					const float Stride = bChase ? 0.88f : (CurrentGait == ERCZombieGait::Investigate ? 0.55f : 0.34f);
					const float LSw = FMath::Sin(VisualPhase);
					const float RSw = FMath::Sin(VisualPhase + PI + 0.22f);
					ApplyVisualBoneRotation(Visual, Spine, bChase ? 0.42f : 0.18f, LSw * (bChase ? 0.18f : 0.08f), bChase ? 0.10f + LSw * 0.08f : 0.06f);
					ApplyVisualBoneRotation(Visual, Chest, bChase ? 0.22f : 0.08f, -LSw * (bChase ? 0.16f : 0.06f), bChase ? LSw * 0.06f : 0.02f);
					float NeckTrackYaw = 0.0f;
					float HeadTrackYaw = 0.0f;
					if (bChase && FocusTarget)
					{
						const int32 HeadIndex = Visual->GetBoneIndex(Head);
						if (HeadIndex != INDEX_NONE)
						{
							const FTransform HeadWorld = GetVisualBoneComponentTransform(Visual, HeadIndex) * Visual->GetComponentTransform();
							FVector ToTarget = FocusTarget->GetActorLocation() - HeadWorld.GetLocation();
							ToTarget.Z = 0.0f;
							if (ToTarget.SizeSquared() > 1.0f)
							{
								const float ResidualYawDeg = FRotator::NormalizeAxis(ToTarget.Rotation().Yaw - GetActorRotation().Yaw);
								const float ResidualYawRad = FMath::DegreesToRadians(FMath::Clamp(ResidualYawDeg, -55.0f, 55.0f));
								NeckTrackYaw = ResidualYawRad * 0.35f;
								HeadTrackYaw = ResidualYawRad * 0.65f;
							}
						}
					}
					ApplyVisualBoneRotation(Visual, Neck, bChase ? -0.24f : -0.04f,
						NeckTrackYaw + FMath::Sin(TimeSeconds * 1.45f + Seed) * (bChase ? 0.03f : 0.04f), 0.0f);
					ApplyVisualBoneRotation(Visual, LShoulder, bChase ? -0.10f + LSw * 0.18f : LSw * 0.06f, 0.0f, bChase ? -0.10f : -0.04f);
					ApplyVisualBoneRotation(Visual, RShoulder, bChase ? -0.10f + RSw * 0.18f : RSw * 0.06f, 0.0f, bChase ? 0.10f : 0.04f);
					ApplyVisualBoneRotation(Visual, LUpLeg, -LSw * Stride, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RUpLeg, -RSw * (Stride * 0.92f), 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, LKnee, FMath::Max(0.0f, LSw) * (bChase ? 1.12f : 0.45f), 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RKnee, FMath::Max(0.0f, RSw) * (bChase ? 1.02f : 0.40f), 0.0f, 0.0f);
					const float ArmPump = bChase ? 0.86f : 0.30f;
					ApplyVisualBoneRotation(Visual, LArm, LSw * ArmPump - (bChase ? 0.25f : 0.08f), 0.0f, -1.32f);
					ApplyVisualBoneRotation(Visual, RArm, RSw * ArmPump - (bChase ? 0.20f : 0.08f), 0.0f, 1.32f);
					ApplyVisualBoneRotation(Visual, LFore, bChase ? -0.78f + LSw * 0.22f : -0.32f, 0.0f, 0.06f);
					ApplyVisualBoneRotation(Visual, RFore, bChase ? -0.82f + RSw * 0.22f : -0.32f, 0.0f, -0.06f);
					ApplyVisualBoneRotation(Visual, Head, bChase ? -0.32f : -0.05f,
						HeadTrackYaw + FMath::Sin(TimeSeconds * 1.9f + Seed) * (bChase ? 0.03f : 0.14f),
						FMath::Sin(TimeSeconds * 2.5f + Seed) * (bChase ? 0.03f : 0.12f));
				}
				else
				{
					ApplyVisualBoneRotation(Visual, Spine, 0.18f + Breath * 0.04f, FMath::Sin(TimeSeconds * 0.9f + Seed) * 0.08f, 0.04f);
					ApplyVisualBoneRotation(Visual, LUpLeg, -0.04f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RUpLeg, 0.04f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, LKnee, 0.10f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RKnee, 0.12f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, LArm, -0.08f + Breath * 0.06f, 0.0f, -1.32f);
					ApplyVisualBoneRotation(Visual, RArm, -0.12f - Breath * 0.06f, 0.0f, 1.32f);
					ApplyVisualBoneRotation(Visual, LFore, -0.24f, 0.0f, 0.06f);
					ApplyVisualBoneRotation(Visual, RFore, -0.26f, 0.0f, -0.06f);
					ApplyVisualBoneRotation(Visual, Head, -0.04f, FMath::Sin(TimeSeconds * 1.1f + Seed) * 0.32f, FMath::Sin(TimeSeconds * 0.7f + Seed) * 0.12f);
				}
				if (bWindup)
				{
					ApplyVisualBoneRotation(Visual, Spine, -0.28f, 0.16f, 0.08f);
					ApplyVisualBoneRotation(Visual, Chest, -0.14f, -0.08f, 0.04f);
					ApplyVisualBoneRotation(Visual, Neck, 0.24f, -0.10f, 0.04f);
					ApplyVisualBoneRotation(Visual, Head, 0.42f, -0.18f, 0.08f);
					ApplyVisualBoneRotation(Visual, LArm, -2.05f, 0.15f, -1.18f);
					ApplyVisualBoneRotation(Visual, RArm, -1.85f, -0.15f, 1.18f);
					ApplyVisualBoneRotation(Visual, LFore, -0.75f, 0.0f, 0.1f);
					ApplyVisualBoneRotation(Visual, RFore, -0.85f, 0.0f, -0.1f);
					ApplyVisualBoneRotation(Visual, LHand, 0.85f, 0.0f, -0.20f);
					ApplyVisualBoneRotation(Visual, RHand, 0.85f, 0.0f, 0.20f);
				}
				else if (bStrike)
				{
					const float BitePulse = FMath::Sin(Strike * PI * 2.0f);
					ApplyVisualBoneRotation(Visual, Spine, 0.20f + Strike * 0.58f, -0.22f * Strike, 0.10f);
					ApplyVisualBoneRotation(Visual, Chest, 0.12f + Strike * 0.34f, -0.12f * Strike, 0.08f);
					ApplyVisualBoneRotation(Visual, Neck, -0.52f * Strike, -0.16f * Strike, 0.08f * Strike);
					ApplyVisualBoneRotation(Visual, Head, -0.62f * Strike - BitePulse * 0.16f,
						-0.24f * Strike + FMath::Sin(TimeSeconds * 17.0f + Seed) * 0.08f * Strike,
						0.18f * Strike);
					ApplyVisualBoneRotation(Visual, LArm, -1.25f + Strike * 0.75f, 0.18f, -1.12f);
					ApplyVisualBoneRotation(Visual, RArm, -1.35f + Strike * 0.85f, -0.18f, 1.12f);
					ApplyVisualBoneRotation(Visual, LFore, -0.22f, 0.0f, 0.05f);
					ApplyVisualBoneRotation(Visual, RFore, -0.22f, 0.0f, -0.05f);
					ApplyVisualBoneRotation(Visual, LHand, 0.95f + BitePulse * 0.08f, 0.0f, -0.28f * Strike);
					ApplyVisualBoneRotation(Visual, RHand, 0.95f - BitePulse * 0.08f, 0.0f, 0.28f * Strike);
				}
				// Final measured-chain gait pass. The HTML-axis rotations are useful
				// for spine/head flavor, but arm/leg direction must be solved in UE
				// component space from the skeleton itself; otherwise the Mixamo
				// T-pose remains horizontal or reverses. Reset only those chains
				// first so the aim pass starts from a clean roll reference.
				if (!bAuthoredRunPose)
				{
					const FName GaitResetBones[] = { LArm, RArm, LFore, RFore, LUpLeg, RUpLeg, LKnee, RKnee };
					for (const FName ResetBone : GaitResetBones)
					{
						const int32 ResetIndex = Visual->GetBoneIndex(ResetBone);
						const FTransform* ResetRest = VisualRestLocalTransforms.Find(ResetBone);
						if (ResetIndex != INDEX_NONE && Visual->BoneSpaceTransforms.IsValidIndex(ResetIndex) && ResetRest)
						{
							Visual->BoneSpaceTransforms[ResetIndex] = *ResetRest;
						}
					}
				}

				const float Swing = bMoving ? FMath::Sin(VisualPhase) : 0.0f;
				const float SwingOpp = bMoving ? FMath::Sin(VisualPhase + PI) : 0.0f;
				if (!bAuthoredRunPose)
				{
				const float NoiseL = FMath::Sin(TimeSeconds * 0.73f + Seed) * 0.55f + FMath::Sin(TimeSeconds * 1.37f + Seed * 0.31f) * 0.30f + FMath::Sin(TimeSeconds * 2.11f + Seed * 0.17f) * 0.15f;
				const float NoiseR = FMath::Sin(TimeSeconds * 0.67f + Seed + 2.3f) * 0.55f + FMath::Sin(TimeSeconds * 1.29f + Seed * 0.43f) * 0.30f + FMath::Sin(TimeSeconds * 1.91f + Seed * 0.19f) * 0.15f;
				float LForwardAmt = bChase ? 0.90f + Swing * 0.08f : (bMoving ? 0.36f + Swing * 0.11f : 0.25f + NoiseL * 0.09f);
				float RForwardAmt = bChase ? 0.88f + SwingOpp * 0.08f : (bMoving ? 0.34f + SwingOpp * 0.11f : 0.24f + NoiseR * 0.09f);
				float LArmSpread = 0.11f;
				float RArmSpread = 0.11f;
				float LArmLift = 0.0f;
				float RArmLift = 0.0f;
				if (bWindup)
				{
					LForwardAmt = (AttackPatternIndex == 1) ? 0.55f : ((AttackPatternIndex == 0) ? 0.78f : 1.02f);
					RForwardAmt = (AttackPatternIndex == 0) ? 0.55f : ((AttackPatternIndex == 1) ? 0.78f : 0.96f);
					LArmSpread = (AttackPatternIndex == 0) ? 0.95f : ((AttackPatternIndex == 2) ? 0.24f : 0.16f);
					RArmSpread = (AttackPatternIndex == 1) ? 0.95f : ((AttackPatternIndex == 2) ? 0.24f : 0.16f);
					LArmLift = (AttackPatternIndex == 0) ? 0.34f : 0.0f;
					RArmLift = (AttackPatternIndex == 1) ? 0.34f : 0.0f;
				}
				else if (bStrike || bAttackRecover)
				{
					const float Follow = bStrike ? Strike : 0.35f;
					LForwardAmt = (AttackPatternIndex == 0) ? 1.10f + Follow * 0.12f : ((AttackPatternIndex == 2) ? 1.06f + Follow * 0.08f : 0.60f);
					RForwardAmt = (AttackPatternIndex == 1) ? 1.10f + Follow * 0.12f : ((AttackPatternIndex == 2) ? 1.02f + Follow * 0.08f : 0.60f);
					LArmSpread = (AttackPatternIndex == 0) ? -0.75f * Follow : ((AttackPatternIndex == 2) ? 0.045f : 0.15f);
					RArmSpread = (AttackPatternIndex == 1) ? -0.75f * Follow : ((AttackPatternIndex == 2) ? 0.045f : 0.15f);
					LArmLift = (AttackPatternIndex == 0) ? -0.22f * Follow : 0.0f;
					RArmLift = (AttackPatternIndex == 1) ? -0.22f * Follow : 0.0f;
				}

				const FVector RightSide = -LeftSide;
				const float LDown = FMath::Max(0.10f, 0.92f - LForwardAmt * 0.55f - LArmLift);
				const float RDown = FMath::Max(0.10f, 0.92f - RForwardAmt * 0.55f - RArmLift);
				const FVector LUpperDir = (ComponentForward * LForwardAmt - ComponentUp * LDown + LeftSide * (LArmSpread + NoiseL * 0.035f)).GetUnsafeNormal();
				const FVector RUpperDir = (ComponentForward * RForwardAmt - ComponentUp * RDown + RightSide * (RArmSpread + NoiseR * 0.035f)).GetUnsafeNormal();
				const FVector LForeDir = (ComponentForward * (LForwardAmt + 0.20f) - ComponentUp * FMath::Max(0.14f, LDown - 0.27f) + LeftSide * (LArmSpread * 0.25f)).GetUnsafeNormal();
				const FVector RForeDir = (ComponentForward * (RForwardAmt + 0.20f) - ComponentUp * FMath::Max(0.14f, RDown - 0.27f) + RightSide * (RArmSpread * 0.25f)).GetUnsafeNormal();
				AimVisualBoneChain(Visual, LArm, LFore, LUpperDir, 1.0f);
				AimVisualBoneChain(Visual, RArm, RFore, RUpperDir, 1.0f);
				AimVisualBoneChain(Visual, LFore, LHand, LForeDir, 0.82f);
				AimVisualBoneChain(Visual, RFore, RHand, RForeDir, 0.82f);

				const float LegAmp = bChase ? 0.72f : (bMoving ? 0.38f : 0.035f);
				const float LLegSwing = bMoving ? Swing * LegAmp : 0.025f;
				const float RLegSwing = bMoving ? SwingOpp * LegAmp : -0.02f;
				const FVector DownDir = -ComponentUp;
				const FVector LThighDir = (DownDir * FMath::Cos(LLegSwing) + ComponentForward * FMath::Sin(LLegSwing)).GetUnsafeNormal();
				const FVector RThighDir = (DownDir * FMath::Cos(RLegSwing) + ComponentForward * FMath::Sin(RLegSwing)).GetUnsafeNormal();
				const float LKneeBend = bMoving ? (0.06f + FMath::Max(0.0f, -Swing) * (bChase ? 0.62f : 0.30f)) : 0.06f;
				const float RKneeBend = bMoving ? (0.06f + FMath::Max(0.0f, -SwingOpp) * (bChase ? 0.62f : 0.30f)) : 0.07f;
				const FVector LShinDir = (LThighDir - ComponentForward * LKneeBend).GetUnsafeNormal();
				const FVector RShinDir = (RThighDir - ComponentForward * RKneeBend).GetUnsafeNormal();
				AimVisualBoneChain(Visual, LUpLeg, LKnee, LThighDir, 0.92f);
				AimVisualBoneChain(Visual, RUpLeg, RKnee, RThighDir, 0.92f);
				AimVisualBoneChain(Visual, LKnee, LFoot, LShinDir, 0.82f);
				AimVisualBoneChain(Visual, RKnee, RFoot, RShinDir, 0.82f);
				}

				if (bWindup || bStrike || bAttackRecover)
				{
					const float Claw = bStrike ? 1.05f : 0.88f;
					ApplyVisualBoneRotation(Visual, LHand, Claw, 0.0f, -0.30f);
					ApplyVisualBoneRotation(Visual, RHand, Claw, 0.0f, 0.30f);
				}
				else if (!bAuthoredRunPose)
				{
					ApplyVisualBoneRotation(Visual, LHand, 0.55f + Breath * 0.08f, 0.0f, 0.0f);
					ApplyVisualBoneRotation(Visual, RHand, 0.55f - Breath * 0.08f, 0.0f, 0.0f);
				}
				else
				{
					ApplyVisualBoneComponentDelta(Visual, LHand, FQuat(ComponentForward, -0.30f - Breath * 0.05f));
					ApplyVisualBoneComponentDelta(Visual, RHand, FQuat(ComponentForward, 0.30f + Breath * 0.05f));
				}
				FRotator RunRotation = VisualBaseRotation;
					RunRotation.Yaw += MeshForwardYawCorrectionDeg;
				if (bChase)
				{
					RunRotation.Pitch += 3.0f;
					RunRotation.Roll += FMath::Sin(VisualPhase * 2.0f) * 2.5f;
				}
				const float AttackLungeCm = bStrike ? Strike * 18.0f : (bWindup ? -3.0f : 0.0f);
				const float RunBobCm = bChase ? (FMath::Abs(Swing) * 3.5f + 1.5f) : (bMoving ? FMath::Abs(Swing) * 1.4f : 0.0f);
				Visual->SetRelativeRotation(RunRotation);
				Visual->SetRelativeLocation(VisualBaseLocation + FVector(AttackLungeCm, 0.0f, RunBobCm));
				if (bRetargetedAttackActive || bRetargetedRunActive)
				{
					for (USkeletalMeshComponent* AttackVisual : ImportedAttackMeshes)
					{
						if (IsValid(AttackVisual))
						{
							AttackVisual->SetRelativeRotation(RunRotation);
							AttackVisual->SetRelativeLocation(VisualBaseLocation + FVector(AttackLungeCm, 0.0f, RunBobCm));
						}
					}
				}
				static bool bLoggedPoseProbe = false;
				if (!bLoggedPoseProbe)
				{
					const int32 ProbeIndex = Visual->GetBoneIndex(LArm);
					const FTransform* RestProbe = VisualRestLocalTransforms.Find(LArm);
					if (ProbeIndex != INDEX_NONE && Visual->BoneSpaceTransforms.IsValidIndex(ProbeIndex) && RestProbe)
					{
						const float DeltaDeg = FMath::RadiansToDegrees(RestProbe->GetRotation().AngularDistance(Visual->BoneSpaceTransforms[ProbeIndex].GetRotation()));
						UE_LOG(LogRC, Warning, TEXT("ZombiePoseProbe: LeftArm local rotation delta %.2f deg, tracked=%d, boneIndex=%d, transforms=%d, left=(%.2f,%.2f,%.2f), forward=(%.2f,%.2f,%.2f), yawcorr=%.1f"),
								DeltaDeg, VisualRestLocalTransforms.Num(), ProbeIndex, Visual->BoneSpaceTransforms.Num(),
								LeftSide.X, LeftSide.Y, LeftSide.Z, ComponentForward.X, ComponentForward.Y, ComponentForward.Z, MeshForwardYawCorrectionDeg);
					}
					bLoggedPoseProbe = true;
				}
			}
		}
		else
		{
			// ---- Dead: procedural collapse, frozen at the final frame ----
			// Root cause of the old arms-up corpse: this branch only rotated the
			// COMPONENT (pitched +88 deg *without* the mesh forward-yaw
			// correction, i.e. about the wrong axis) while the bones still held
			// the rest T-pose -- arms straight out horizontally, which the wrong
			// rotation threw straight up out of the ground. Now the fall uses the
			// corrected forward axis and ApplyCorpsePose() aims the limbs at the
			// floor, so the body tips over and the arms/legs settle DOWN.
			const float K = FMath::Clamp(DeathVisualTimer / FMath::Max(0.05f, CorpseCollapseTime), 0.0f, 1.0f);
			const float Ease = 1.0f - FMath::Pow(1.0f - K, 3.0f);
			ApplyCorpsePose(Visual, ComponentForward, ComponentUp, LeftSide, K);
			FRotator CorpseRotation = VisualBaseRotation;
			if (!bImportedVisualIsCrawler && !bImportedVisualIsWolf)
			{
				// Yaw correction FIRST, then the fall pitch about the actor's
				// right axis -- the same order the walk/run branch uses.
				CorpseRotation.Yaw += MeshForwardYawCorrectionDeg;
				CorpseRotation.Pitch += (bCorpseFallsForward ? 78.0f : 82.0f) * Ease;
				CorpseRotation.Roll += 14.0f * Ease * CorpseFallSide;
			}
			Visual->SetRelativeRotation(CorpseRotation);
			// The visual pivots at its own origin, which sits at the capsule
			// bottom (VisualBaseLocation Z = -88): the fall rotates about the
			// feet, so the prone body already lies on the floor. Only a small
			// lift is needed to keep it from sinking into the ground plane.
			const float LiftCm = (bImportedVisualIsCrawler || bImportedVisualIsWolf) ? 2.0f : 6.0f;
			Visual->SetRelativeLocation(VisualBaseLocation + FVector(0.0f, 0.0f, LiftCm * Ease));
		}
		Visual->MarkRefreshTransformDirty();
		Visual->RefreshBoneTransforms(nullptr);
	}
	// Collapse finished: the pose above is final, so freeze it and stop the
	// actor ticking. A settled corpse costs nothing per frame (40 zombies, many
	// corpses) and the pose can never drift back to a rest/idle pose.
	if (bDead && !bCorpseSettled && DeathVisualTimer >= FMath::Max(0.05f, CorpseCollapseTime))
	{
		SettleCorpse();
	}
}
