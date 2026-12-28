// Ruined City -- Stage 1 feel. See RCWatchComponent.h.
#include "RCWatchComponent.h"

#include "Engine/World.h"

URCWatchComponent::URCWatchComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void URCWatchComponent::BeginPlay()
{
	Super::BeginPlay();
	MissionStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	CurrentSector = GetOwner() ? ComputeSectorForLocation(GetOwner()->GetActorLocation()) : FString(TEXT("--"));
}

void URCWatchComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (GetOwner() == nullptr)
	{
		return;
	}
	const FString NewSector = ComputeSectorForLocation(GetOwner()->GetActorLocation());
	if (!NewSector.Equals(CurrentSector))
	{
		CurrentSector = NewSector;
		OnSectorChanged.Broadcast(CurrentSector);
	}
}

FString URCWatchComponent::GetSectorText() const
{
	return FString::Printf(TEXT("SECTOR %s"), *CurrentSector);
}

float URCWatchComponent::GetMissionElapsedSeconds() const
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : MissionStartTime;
	return FMath::Max(0.0f, Now - MissionStartTime);
}

FString URCWatchComponent::GetTimeText() const
{
	const int32 TotalSeconds = FMath::FloorToInt(GetMissionElapsedSeconds());
	return FString::Printf(TEXT("%02d:%02d"), TotalSeconds / 60, TotalSeconds % 60);
}

FString URCWatchComponent::ComputeSectorForLocation(const FVector& LocationCm) const
{
	// UE_X = south+, UE_Y = east+ (research/html-extract.md section UE coordinate decision).
	const float SouthM = LocationCm.X / 100.0f;
	const float EastM = LocationCm.Y / 100.0f;
	const int32 Column = FMath::FloorToInt(EastM / TileSizeM);
	const int32 Row = FMath::FloorToInt(SouthM / TileSizeM);
	if (Column < 0 || Column >= NumColumns || Row < 0 || Row >= NumRows)
	{
		return TEXT("--");
	}
	return FString::Printf(TEXT("%c%d"), TCHAR('A' + Column), Row + 1);
}
