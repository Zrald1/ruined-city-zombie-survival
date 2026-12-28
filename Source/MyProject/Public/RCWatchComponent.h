// Ruined City -- Stage 1 feel.
// Watch data-provider shell: sector badge (A1--F4) + mission clock, tick-updated.
// Sector math follows research/html-extract.md: 60 m tiles, A1 at origin; UE mapping
// UE_X = three_Z (south+), UE_Y = three_X (east+), so column comes from Y, row from X.
// S5 binds GetSectorText()/GetTimeText()/OnSectorChanged for the watch UMG + sector badge.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RCWatchComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRCWatchSectorChanged, const FString&, NewSector);

UCLASS(ClassGroup = (RC), meta = (BlueprintSpawnableComponent))
class MYPROJECT_API URCWatchComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URCWatchComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Sector id like "C2", or "--" when the owner is outside the 360x240 m grid.
	UFUNCTION(BlueprintPure, Category = "RC|Watch")
	FString GetSectorName() const { return CurrentSector; }

	UFUNCTION(BlueprintPure, Category = "RC|Watch")
	FString GetSectorText() const;

	UFUNCTION(BlueprintPure, Category = "RC|Watch")
	float GetMissionElapsedSeconds() const;

	// MM:SS mission clock for the watch face.
	UFUNCTION(BlueprintPure, Category = "RC|Watch")
	FString GetTimeText() const;

	UPROPERTY(BlueprintAssignable, Category = "RC|Watch")
	FRCWatchSectorChanged OnSectorChanged;

protected:
	// Spec grid: 6 columns (A--F) x 4 rows (1--4) of 60 m tiles.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Watch", meta = (ClampMin = "1.0"))
	float TileSizeM = 60.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Watch", meta = (ClampMin = "1"))
	int32 NumColumns = 6;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Watch", meta = (ClampMin = "1"))
	int32 NumRows = 4;

private:
	FString CurrentSector = TEXT("--");
	float MissionStartTime = 0.0f;

	FString ComputeSectorForLocation(const FVector& LocationCm) const;
};
