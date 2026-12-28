// Ruined City -- sense helper implementation (Stage 2, senses-sync owner).
#include "RCSenseUtil.h"

#include "CollisionQueryParams.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "RCCoverZone.h"

namespace
{
	// Compiled S1 defaults (== Balance.csv defaults; used when Balance is null
	// and no World can resolve the subsystem instance).
	constexpr float RCSightOpenFallbackCm = 1800.0f;
	constexpr float RCSightCoveredFallbackCm = 550.0f;
	constexpr float RCSightHalfAngleFallbackDeg = 35.0f;
	constexpr float RCReturnFallbackS = 8.0f;
	constexpr float RCCoverMultFallback = 0.25f;
	constexpr float RCTrapLethalFallback = 999.0f;
	constexpr float RCEyeFallbackHeightCm = 150.0f;

	const URCBalanceData* ResolveBalance(UWorld* World, URCBalanceData* Balance)
	{
		if (Balance)
		{
			return Balance;
		}
		if (World)
		{
			return URCBalanceData::Get(World);
		}
		return nullptr;
	}

	FVector ViewerEyeLocation(const AActor* Viewer)
	{
		// APawn::GetPawnViewLocation = actor location + BaseEyeHeight (verified
		// UE5 API). Non-pawns have no eye height; use a standing eye offset.
		if (const APawn* Pawn = Cast<APawn>(Viewer))
		{
			return Pawn->GetPawnViewLocation();
		}
		return Viewer->GetActorLocation() + FVector(0.0f, 0.0f, RCEyeFallbackHeightCm);
	}
}

float URCSenseUtil::GetSightRangeCm(UWorld* World, AActor* Target, URCBalanceData* Balance)
{
	float OpenCm = RCSightOpenFallbackCm;
	float CoveredCm = RCSightCoveredFallbackCm;
	if (const URCBalanceData* Resolved = ResolveBalance(World, Balance))
	{
		if (Resolved->ZombieSightRange > 0.0f)
		{
			OpenCm = Resolved->ZombieSightRange * 100.0f;
		}
		if (Resolved->ZombieSightCovered > 0.0f)
		{
			CoveredCm = Resolved->ZombieSightCovered * 100.0f;
		}
	}
	// Frozen S1 API: null World/Target safely returns OpenCm (fail-open).
	return ARCCoverZone::GetSightRangeCm(World, Target, OpenCm, CoveredCm);
}

float URCSenseUtil::GetSightRangeM(UWorld* World, AActor* Target, URCBalanceData* Balance)
{
	return GetSightRangeCm(World, Target, Balance) / 100.0f;
}

float URCSenseUtil::GetSightHalfAngleDeg(URCBalanceData* Balance)
{
	if (Balance && Balance->ZombieSightHalfAngle > 0.0f)
	{
		return Balance->ZombieSightHalfAngle;
	}
	return RCSightHalfAngleFallbackDeg;
}

bool URCSenseUtil::IsTargetHiddenInCover(UWorld* World, AActor* Target)
{
	return ARCCoverZone::IsActorHiddenInAnyCover(World, Target);
}

float URCSenseUtil::GetHearingRangeM(const FRCNoiseEvent& Event)
{
	return FMath::Max(0.0f, Event.Radius);
}

float URCSenseUtil::CalcHearingRangeM(float BaseRadiusM, float Intensity01, bool bInstigatorHidden, float CoverMultiplier)
{
	const float ClampedBase = FMath::Max(0.0f, BaseRadiusM);
	const float ClampedIntensity = FMath::Clamp(Intensity01, 0.0f, 1.0f);
	const float Mult = bInstigatorHidden ? FMath::Clamp(CoverMultiplier, 0.01f, 1.0f) : 1.0f;
	return ClampedBase * ClampedIntensity * Mult;
}

float URCSenseUtil::CalcHearingRangeMWithBalance(float BaseRadiusM, float Intensity01, bool bInstigatorHidden, URCBalanceData* Balance)
{
	const float Mult = (Balance && Balance->CoverNoiseMultiplier > 0.0f)
		? Balance->CoverNoiseMultiplier
		: RCCoverMultFallback;
	return CalcHearingRangeM(BaseRadiusM, Intensity01, bInstigatorHidden, Mult);
}

bool URCSenseUtil::CanHearNoise(const FVector& ListenerLocation, const FRCNoiseEvent& Event)
{
	if (Event.Radius <= 0.0f)
	{
		return false;
	}
	const float DistCm = FVector::Dist(ListenerLocation, Event.Origin);
	return DistCm <= Event.Radius * 100.0f;
}

bool URCSenseUtil::ShouldSpreadAlertTo(const FVector& ListenerLocation, const FRCNoiseEvent& Event)
{
	// Spread uses the exact same ring agreement as direct hearing: a mate
	// inside the broadcast ring investigates Event.Origin.
	return CanHearNoise(ListenerLocation, Event);
}

bool URCSenseUtil::HasLineOfSightRay(UWorld* World, FVector Start, FVector End, AActor* IgnoreA, AActor* IgnoreB)
{
	if (!World)
	{
		return false;
	}
	FCollisionQueryParams Params(FName(TEXT("RCSenseLOS")), false);
	if (IgnoreA)
	{
		Params.AddIgnoredActor(IgnoreA);
	}
	if (IgnoreB && IgnoreB != IgnoreA)
	{
		Params.AddIgnoredActor(IgnoreB);
	}
	FHitResult Hit;
	// Verified UE5 signature: LineTraceSingleByChannel(OutHit, Start, End,
	// Channel, Params, ResponseParam). Only blocking hits occlude sight.
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	return !bHit || !Hit.bBlockingHit;
}

bool URCSenseUtil::HasLineOfSightToActor(UWorld* World, AActor* Viewer, AActor* Target)
{
	if (!World || !Viewer || !Target || Viewer == Target)
	{
		return false;
	}
	const FVector Eye = ViewerEyeLocation(Viewer);
	const FVector TargetPoint = Target->GetActorLocation();
	return HasLineOfSightRay(World, Eye, TargetPoint, Viewer, Target);
}

bool URCSenseUtil::IsInSightCone(FVector ViewerLocation, FVector ViewerForward, FVector TargetLocation, float HalfAngleDeg)
{
	const FVector ToTarget = TargetLocation - ViewerLocation;
	if (ToTarget.SizeSquared() < 1.0f)
	{
		return true;
	}
	const float ClampedHalf = FMath::Clamp(HalfAngleDeg, 0.0f, 90.0f);
	const float CosHalf = FMath::Cos(FMath::DegreesToRadians(ClampedHalf));
	const float Dot = FVector::DotProduct(ViewerForward.GetSafeNormal(), ToTarget.GetSafeNormal());
	return Dot >= CosHalf;
}

bool URCSenseUtil::CanSeeTarget(UWorld* World, AActor* Viewer, AActor* Target, URCBalanceData* Balance)
{
	if (!World || !Viewer || !Target || Viewer == Target)
	{
		return false;
	}
	// 1. Cover-aware range gate (cheapest test first).
	const float RangeCm = GetSightRangeCm(World, Target, Balance);
	const FVector Eye = ViewerEyeLocation(Viewer);
	const FVector TargetPoint = Target->GetActorLocation();
	if (FVector::Dist(Eye, TargetPoint) > RangeCm)
	{
		return false;
	}
	// 2. Sight cone around actor forward (S2 approximation of view direction).
	const URCBalanceData* Resolved = ResolveBalance(World, Balance);
	const float HalfAngle = (Resolved && Resolved->ZombieSightHalfAngle > 0.0f)
		? Resolved->ZombieSightHalfAngle
		: RCSightHalfAngleFallbackDeg;
	if (!IsInSightCone(Eye, Viewer->GetActorForwardVector(), TargetPoint, HalfAngle))
	{
		return false;
	}
	// 3. Geometry LOS (most expensive test last).
	return HasLineOfSightRay(World, Eye, TargetPoint, Viewer, Target);
}

float URCSenseUtil::GetReturnTimeS(URCBalanceData* Balance)
{
	if (Balance && Balance->ZombieReturnTime > 0.0f)
	{
		return Balance->ZombieReturnTime;
	}
	return RCReturnFallbackS;
}

float URCSenseUtil::LastStimulusAgeS(float WorldTimeNow, float LastStimulusTime)
{
	return FMath::Max(0.0f, WorldTimeNow - LastStimulusTime);
}

float URCSenseUtil::AlertLevel01(float WorldTimeNow, float LastStimulusTime, URCBalanceData* Balance)
{
	const float ReturnT = GetReturnTimeS(Balance);
	const float Age = LastStimulusAgeS(WorldTimeNow, LastStimulusTime);
	if (Age <= 0.0f)
	{
		return 1.0f;
	}
	if (Age >= ReturnT)
	{
		return 0.0f;
	}
	return 1.0f - Age / ReturnT;
}

bool URCSenseUtil::ShouldReturnHome(float WorldTimeNow, float LastStimulusTime, URCBalanceData* Balance)
{
	// Never-stimulated (-1000 init) yields a huge age, so this is true: a
	// zombie with no stimulus belongs at/near its post.
	return LastStimulusAgeS(WorldTimeNow, LastStimulusTime) >= GetReturnTimeS(Balance);
}

float URCSenseUtil::TimeUntilReturnS(float WorldTimeNow, float LastStimulusTime, URCBalanceData* Balance)
{
	return FMath::Max(0.0f, GetReturnTimeS(Balance) - LastStimulusAgeS(WorldTimeNow, LastStimulusTime));
}

bool URCSenseUtil::IsTrapDamageLethal(float DamageAmount, URCBalanceData* Balance)
{
	// Kill-credit only. The zombie TakeDamage path takes ALL damage with no
	// trap branch per the stage-2 frozen contract; never gate damage on this.
	const float LethalAt = (Balance && Balance->TrapDamage > 0.0f) ? Balance->TrapDamage : RCTrapLethalFallback;
	return DamageAmount >= LethalAt;
}
