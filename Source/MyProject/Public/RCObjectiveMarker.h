// Ruined City -- floating objective marker (Stage 3, solo-authored).
// Spawned and driven by ARCObjectiveManager: beacon arrow + distance readout,
// code-built components only (no assets). ASCII-only text.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCObjectiveMarker.generated.h"

class UArrowComponent;
class UPointLightComponent;
class UTextRenderComponent;

UCLASS()
class MYPROJECT_API ARCObjectiveMarker : public AActor
{
	GENERATED_BODY()

public:
	ARCObjectiveMarker();

	/** Point the marker at Target with Title shown; distance updates in Tick. */
	UFUNCTION(BlueprintCallable, Category = "RC|Objectives")
	void SetTarget(const FVector& Target, const FString& Title);

	/** Hide the marker (chain finished / no active objective). */
	UFUNCTION(BlueprintCallable, Category = "RC|Objectives")
	void ClearTarget();

	virtual void Tick(float DeltaTime) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Objectives")
	TObjectPtr<USceneComponent> Root = nullptr;

	/** Beacon arrow floating above the target, pointing down. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Objectives")
	TObjectPtr<UArrowComponent> BeaconArrow = nullptr;

	/** Distance + title readout. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Objectives")
	TObjectPtr<UTextRenderComponent> Label = nullptr;

	/** Night-readable accent light (subtle, flare-punctuated look). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Objectives")
	TObjectPtr<UPointLightComponent> BeaconLight = nullptr;

private:
	FVector TargetLocation = FVector::ZeroVector;
	bool bHasTarget = false;
	FString TitleText;
};
