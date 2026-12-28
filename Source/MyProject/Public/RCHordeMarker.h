// Ruined City -- horde home marker (Stage 2; cites stages/stage-2.md).
// Native class the level generator already spawns by path
// (Content/Python/gen_ruined_city.py CPP_CLASSES["horde"] =
// "/Script/MyProject.RCHordeMarker") at each Hordes.csv home cell.
// UPROPERTYs mirror the Hordes.csv columns id/district/home_cx/home_cz/wander_r/
// count (Content/RuinedCity/Layout/Schema.md section 2) so markers, CSV rows, and
// URCZombieSpawner share one vocabulary. Frozen S1 mapping: UE_X_cm = three_z_m *
// 100 (south+), UE_Y_cm = three_x_m * 100 (east+); three.js x is east+, z is south+.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCHordeMarker.generated.h"

class USceneComponent;

/**
 * Placed home cell for one zombie horde. The generator spawns one per Hordes.csv
 * row; designers may move it, retune Count/WanderRadius, or add marker-only hordes.
 * URCZombieSpawner reads these at world BeginPlay (CSV rows match markers by
 * HordeId first, then by proximity to the row home).
 */
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT_API ARCHordeMarker : public AActor
{
	GENERATED_BODY()

public:
	ARCHordeMarker();

	/** Hordes.csv `id` column (e.g. HORDE_PLAZA). NAME_None = match rows by proximity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	FName HordeId = NAME_None;

	/** Hordes.csv `district` column (e.g. C3). Display/difficulty grouping only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	FName District = NAME_None;

	/** Hordes.csv `home_cx` column: home cell X in three.js meters (east+). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (Units = "m"))
	float HomeCx = 0.0f;

	/** Hordes.csv `home_cz` column: home cell Z in three.js meters (south+). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (Units = "m"))
	float HomeCz = 0.0f;

	/** Hordes.csv `wander_r` column: scatter/wander radius in meters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (Units = "m", ClampMin = "1.0"))
	float WanderRadius = 20.0f;

	/** Hordes.csv `count` column: zombies to populate (pre difficulty scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde", meta = (ClampMin = "0"))
	int32 Count = 6;

	/** Hordes.csv `notes` column: free text for designers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	FString Notes;

	/**
	 * True (default): the spawner uses this actor's placed location as the horde
	 * home, so dragging the marker in the viewport retunes the spawn. False: the
	 * spawner converts HomeCx/HomeCz instead (CSV-exact placement).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Horde")
	bool bUsePlacedTransformAsHome = true;

	/** Root component (the placed transform the spawner may use as home). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Horde")
	TObjectPtr<USceneComponent> MarkerRoot;

	/** Home cell converted to UE coords (X = south+, Y = east+, cm). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	FVector GetHomeLocation(float HeightCm = 100.0f) const;

	/** Effective home: placed location or converted HomeCx/HomeCz (see flag). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	FVector GetEffectiveHomeLocation(float FallbackHeightCm = 100.0f) const;

	/** Wander radius in cm (clamped to at least 100 cm). */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	float GetWanderRadiusCm() const;

	/** Frozen S1 three.js-meters to UE-cm conversion. */
	UFUNCTION(BlueprintPure, Category = "RC|Horde")
	static FVector ThreeToUELocation(float ThreeX, float ThreeZ, float HeightCm);

	/** Uniform random point in the disc around HomeUE (area-correct sqrt scatter). */
	static FVector ScatterAround(const FVector& HomeUE, float RadiusCm, FRandomStream& Stream);

	/** C++ scatter around this marker's effective home. */
	FVector PickScatterPoint(FRandomStream& Stream) const;

	/** Blueprint scatter around this marker's effective home (unseeded). */
	UFUNCTION(BlueprintCallable, Category = "RC|Horde")
	FVector GetRandomPointInRadius() const;
};
