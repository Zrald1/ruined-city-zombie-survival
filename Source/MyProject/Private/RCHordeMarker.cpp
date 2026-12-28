// Ruined City -- horde marker implementation.
#include "RCHordeMarker.h"

#include "Components/SceneComponent.h"

ARCHordeMarker::ARCHordeMarker()
{
	PrimaryActorTick.bCanEverTick = false;
	MarkerRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MarkerRoot"));
	RootComponent = MarkerRoot;
}

FVector ARCHordeMarker::ThreeToUELocation(float ThreeX, float ThreeZ, float HeightCm)
{
	// Frozen S1 mapping: UE_X_cm = three_z * 100, UE_Y_cm = three_x * 100.
	return FVector(ThreeZ * 100.0f, ThreeX * 100.0f, HeightCm);
}

FVector ARCHordeMarker::GetHomeLocation(float HeightCm) const
{
	return ThreeToUELocation(HomeCx, HomeCz, HeightCm);
}

FVector ARCHordeMarker::GetEffectiveHomeLocation(float FallbackHeightCm) const
{
	if (bUsePlacedTransformAsHome && MarkerRoot)
	{
		return GetActorLocation();
	}
	return GetHomeLocation(FallbackHeightCm);
}

float ARCHordeMarker::GetWanderRadiusCm() const
{
	return FMath::Max(100.0f, WanderRadius * 100.0f);
}

FVector ARCHordeMarker::ScatterAround(const FVector& HomeUE, float RadiusCm, FRandomStream& Stream)
{
	const float SafeRadius = FMath::Max(1.0f, RadiusCm);
	const float Angle = Stream.FRand() * 2.0f * PI;
	const float Dist = SafeRadius * FMath::Sqrt(Stream.FRand());
	return HomeUE + FVector(Dist * FMath::Cos(Angle), Dist * FMath::Sin(Angle), 0.0f);
}

FVector ARCHordeMarker::PickScatterPoint(FRandomStream& Stream) const
{
	return ScatterAround(GetEffectiveHomeLocation(), GetWanderRadiusCm(), Stream);
}

FVector ARCHordeMarker::GetRandomPointInRadius() const
{
	FRandomStream Stream(FMath::Rand());
	return PickScatterPoint(Stream);
}
