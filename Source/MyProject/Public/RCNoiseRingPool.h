// Ruined City -- pooled expanding ground rings for noise events (Stage 1).
// Debug-draw based (DrawDebugCircle): zero binary assets per stage-1 rules.
// Line style per source uses the html-extract telegraph palette. S5 may replace
// the draw call with Niagara/decal rings behind the same OnNoiseEmitted hook.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCNoiseTypes.h"
#include "RCNoiseRingPool.generated.h"

/** One pooled ring slot (plain struct; pool only, never serialized). */
struct FRCRingSlot
{
	bool bActive = false;
	FVector Center = FVector::ZeroVector;
	float MaxRadiusCm = 0.0f;
	float Age = 0.0f;
	float Life = 1.2f;
	FColor Color = FColor::White;
	float Thickness = 4.0f;
	int32 Segments = 48;
};

UCLASS(Blueprintable)
class MYPROJECT_API ARCNoiseRingPool : public AActor
{
	GENERATED_BODY()

public:
	ARCNoiseRingPool();

	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Spawn one expanding ring from a noise event (also the delegate handler). */
	UFUNCTION(BlueprintCallable, Category = "RC|Noise")
	void SpawnRing(const FRCNoiseEvent& Event);

	/** Delegate hook: forwards subsystem broadcasts into SpawnRing. */
	UFUNCTION()
	void OnNoiseReceived(const FRCNoiseEvent& NoiseEvent);

	/** Deactivate all rings immediately. */
	UFUNCTION(BlueprintCallable, Category = "RC|Noise")
	void ClearRings();

	/** Master toggle (debug menu / perf); disabling also clears live rings. */
	UFUNCTION(BlueprintCallable, Category = "RC|Noise")
	void SetRingsEnabled(bool bEnabled);

	/** Fixed pool size; oldest live ring is stolen when exhausted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise", meta = (ClampMin = "1", ClampMax = "128"))
	int32 PoolSize = 32;

	/** Seconds for one ring to expand to full radius and die. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise", meta = (ClampMin = "0.1"))
	float RingLife = 1.2f;

protected:
	UPROPERTY(EditAnywhere, Category = "RC|Noise")
	bool bRingsEnabled = true;

	TArray<FRCRingSlot> Slots;

	static void StyleForSource(ERCNoiseSource Source, FColor& OutColor, float& OutThickness, int32& OutSegments);
};
