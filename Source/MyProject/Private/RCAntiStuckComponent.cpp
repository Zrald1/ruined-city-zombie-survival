// Ruined City -- anti-stuck steering implementation (Stage 2, senses-sync).
#include "RCAntiStuckComponent.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

URCAntiStuckComponent::URCAntiStuckComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bWantsInitializeComponent = false;
}

void URCAntiStuckComponent::BeginPlay()
{
	Super::BeginPlay();
	ResetStuckState();
}

void URCAntiStuckComponent::SetChasing(bool bIsChasing, FVector DesiredDirection)
{
	bChasing = bIsChasing;
	// Horizontal intent only; drop vertical so slopes and step-ups never read
	// as "no intent". Near-zero intent disables detection (see TickComponent).
	DesiredDirection.Z = 0.0f;
	if (DesiredDirection.SizeSquared() < KINDA_SMALL_NUMBER)
	{
		DesiredDir = FVector::ZeroVector;
	}
	else
	{
		DesiredDir = DesiredDirection.GetSafeNormal();
	}
}

FVector URCAntiStuckComponent::GetUnstickVector() const
{
	return bStuck ? CurrentUnstickDir : FVector::ZeroVector;
}

void URCAntiStuckComponent::ResetStuckState()
{
	bStuck = false;
	CurrentUnstickDir = FVector::ZeroVector;
	LowSpeedTimeS = 0.0f;
	RecoverTimeAccumS = 0.0f;
	RetestTimerS = 0.0f;
	SideSign = 1.0f;
}

void URCAntiStuckComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (DeltaTime <= 0.0f)
	{
		return;
	}
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}

	// No chase intent: detection off. Clear an active stuck flag (with a
	// broadcast) so the brain stops sidestepping the moment it stops chasing.
	if (!bChasing || DesiredDir.IsNearlyZero())
	{
		LowSpeedTimeS = 0.0f;
		if (bStuck)
		{
			SetStuck(false);
		}
		return;
	}

	// Horizontal speed only: falling or step-up velocity must not fake progress.
	const float SpeedCmS = Owner->GetVelocity().Size2D();

	if (!bStuck)
	{
		if (SpeedCmS < StuckSpeedThresholdCmS)
		{
			LowSpeedTimeS += DeltaTime;
		}
		else
		{
			LowSpeedTimeS = 0.0f;
			return;
		}

		if (LowSpeedTimeS < StuckTimeThresholdS)
		{
			return;
		}
		if (!bRequireObstacleConfirm)
		{
			SetStuck(true);
			return;
		}
		// Low speed sustained: confirm with a forward capsule sweep. Clear
		// sweeps still trip the flag at NoProgressTimeS (nav-edge backstop).
		if (IsPathBlocked(DesiredDir, ProbeDistanceCm) || LowSpeedTimeS >= NoProgressTimeS)
		{
			SetStuck(true);
		}
		return;
	}

	// Stuck: auto-recover once real speed returns, else keep re-testing sides.
	if (SpeedCmS >= RecoverSpeedThresholdCmS)
	{
		RecoverTimeAccumS += DeltaTime;
		if (RecoverTimeAccumS >= RecoverTimeS)
		{
			SetStuck(false);
		}
		return;
	}
	RecoverTimeAccumS = 0.0f;

	RetestTimerS += DeltaTime;
	if (RetestTimerS >= UnstickRetestTimeS)
	{
		RetestTimerS = 0.0f;
		PickUnstickDir();
	}
}

void URCAntiStuckComponent::SetStuck(bool bNewStuck)
{
	if (bStuck == bNewStuck)
	{
		return;
	}
	bStuck = bNewStuck;
	if (bStuck)
	{
		RecoverTimeAccumS = 0.0f;
		RetestTimerS = 0.0f;
		PickUnstickDir();
	}
	else
	{
		CurrentUnstickDir = FVector::ZeroVector;
		LowSpeedTimeS = 0.0f;
		RecoverTimeAccumS = 0.0f;
		RetestTimerS = 0.0f;
	}
	OnStuckChanged.Broadcast(bStuck, GetUnstickVector());
}

void URCAntiStuckComponent::PickUnstickDir()
{
	// Candidates: desired dir rotated +/- SidestepAngleDeg around Up, starting
	// with the preferred side (alternates every retest to escape corners).
	// Each side is sweep-tested at 75% probe range; first clear side wins.
	const float ProbeShort = ProbeDistanceCm * 0.75f;
	const FVector SideA = DesiredDir.RotateAngleAxis(SideSign * SidestepAngleDeg, FVector::UpVector);
	const FVector SideB = DesiredDir.RotateAngleAxis(-SideSign * SidestepAngleDeg, FVector::UpVector);
	SideSign = -SideSign;

	if (!IsPathBlocked(SideA, ProbeShort))
	{
		CurrentUnstickDir = SideA.GetSafeNormal();
		return;
	}
	if (!IsPathBlocked(SideB, ProbeShort))
	{
		CurrentUnstickDir = SideB.GetSafeNormal();
		return;
	}
	// Both sides blocked (dead end): back out if the rear is open, else keep
	// the preferred side so the zombie slides along the wall instead of
	// freezing -- the retest timer keeps searching while stuck.
	const FVector Back = -DesiredDir;
	if (!IsPathBlocked(Back, ProbeDistanceCm * 0.5f))
	{
		CurrentUnstickDir = Back.GetSafeNormal();
		return;
	}
	CurrentUnstickDir = SideA.GetSafeNormal();
}

bool URCAntiStuckComponent::IsPathBlocked(const FVector& Dir, float DistanceCm) const
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || Dir.IsNearlyZero() || DistanceCm <= 0.0f)
	{
		return false;
	}
	const FVector Start = Owner->GetActorLocation();
	const FVector End = Start + Dir.GetSafeNormal() * DistanceCm;
	// Character-sized capsule (radius, half-height) per CollisionShape API.
	const FCollisionShape Probe = FCollisionShape::MakeCapsule(ProbeRadiusCm, ProbeHalfHeightCm);
	FCollisionQueryParams Params(FName(TEXT("RCAntiStuck")), false);
	Params.AddIgnoredActor(Owner);

	// Verified UE5 signature: SweepSingleByChannel(OutHit, Start, End, Rot,
	// Channel, Shape, Params). Two channels: WorldStatic catches walls and
	// props, Pawn catches other zombies/body-blocks (sidestepping horde-mates
	// is desired). Only blocking hits count; overlaps are ignored.
	FHitResult HitStatic;
	if (World->SweepSingleByChannel(HitStatic, Start, End, FQuat::Identity, ECC_WorldStatic, Probe, Params)
		&& HitStatic.bBlockingHit)
	{
		return true;
	}
	FHitResult HitPawn;
	if (World->SweepSingleByChannel(HitPawn, Start, End, FQuat::Identity, ECC_Pawn, Probe, Params)
		&& HitPawn.bBlockingHit)
	{
		return true;
	}
	return false;
}
