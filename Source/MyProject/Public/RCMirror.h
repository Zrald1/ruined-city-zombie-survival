// Ruined City — RCMirror.h
// Big freestanding mirror with a live planar-reflection face. Lets the
// first-person player see their own armed third-person body (which is
// owner-hidden) reflected in true mirror image.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCMirror.generated.h"

class UPlanarReflectionComponent;
class UStaticMeshComponent;

UCLASS()
class MYPROJECT_API ARCMirror : public AActor
{
	GENERATED_BODY()

public:
	ARCMirror();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<UStaticMeshComponent> Frame;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<UStaticMeshComponent> Glass;

	// Reflects across its local XY plane — normal is the component's +Z,
	// rotated so it points out of the glass face toward the viewer.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<UPlanarReflectionComponent> Reflection;
};
