// Ruined City -- cover volume (Stage-1 FROZEN interface).
// Rule: overlap + crouch = HIDDEN (noise x0.25 via subsystem, AI sight 18 -> 5.5 m
// via GetSightRangeCmFor). Placed by the level generator from Layout/covers.csv.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCCoverZone.generated.h"

class UBoxComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRCCoverOverlap, ARCCoverZone*, Zone, AActor*, Actor);

UCLASS(Blueprintable)
class MYPROJECT_API ARCCoverZone : public AActor
{
	GENERATED_BODY()

public:
	ARCCoverZone();

	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

	/**
	 * FROZEN: true when Other overlaps this volume AND is crouching.
	 * Characters use ACharacter::IsCrouched(); non-characters must carry the
	 * "Crouched" actor tag (used by scripted/decorative sneaking actors).
	 */
	UFUNCTION(BlueprintCallable, Category = "RC|Cover")
	bool IsHiddenFor(AActor* Other) const;

	/** Sight range (cm) an AI should use against Target for THIS zone. */
	UFUNCTION(BlueprintCallable, Category = "RC|Cover")
	float GetSightRangeCmFor(AActor* Target) const;

	/** True when ANY cover zone in the world hides Actor. */
	UFUNCTION(BlueprintCallable, Category = "RC|Cover")
	static bool IsActorHiddenInAnyCover(UWorld* World, AActor* Actor);

	/** World-space sight range (cm) against Actor: covered 550 vs open 1800. */
	UFUNCTION(BlueprintCallable, Category = "RC|Cover")
	static float GetSightRangeCm(UWorld* World, AActor* Actor, float OpenCm = 1800.0f, float CoveredCm = 550.0f);

	/** Overlap volume (root component); extents come from covers.csv placements. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Cover")
	TObjectPtr<UBoxComponent> CoverVolume;

	/** Noise multiplier applied by the subsystem when hidden (frozen default 0.25). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Cover", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float NoiseMultiplier = 0.25f;

	/** AI sight vs a visible target (PRD 18 m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Cover")
	float SightOpenCm = 1800.0f;

	/** AI sight vs a target hidden in this zone (frozen 5.5 m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Cover")
	float SightCoveredCm = 550.0f;

	/** Fired when a pawn enters/exits the volume (HUD HIDDEN chip listens). */
	UPROPERTY(BlueprintAssignable, Category = "RC|Cover")
	FOnRCCoverOverlap OnActorEnterCover;
	UPROPERTY(BlueprintAssignable, Category = "RC|Cover")
	FOnRCCoverOverlap OnActorExitCover;

protected:
	UFUNCTION()
	void HandleOverlapBegin(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleOverlapEnd(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

private:
	/** Live overlap cache (weak: actors may be destroyed inside the volume). */
	UPROPERTY()
	TSet<TWeakObjectPtr<AActor>> OverlappingActors;

	static bool IsCrouchedActor(const AActor* Other);
};
