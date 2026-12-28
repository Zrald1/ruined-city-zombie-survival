#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RCFirstPersonMeshStripper.generated.h"

class USkeletalMesh;

/**
 * Editor utility used by the project automation to derive the first-person
 * arms mesh from the original Manny skeletal mesh without an FBX round trip.
 */
UCLASS()
class MYPROJECT_API URCFirstPersonMeshStripper : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Removes every imported triangle that is not part of the hand/forearm
	 * chains, plus the lower part of the upper arms. This operates on the
	 * mesh's editor import data, preserving the original skeleton, bind pose,
	 * materials, UVs, sockets, and animation compatibility.
	 */
	UFUNCTION(BlueprintCallable, Category = "RuinedCity|Editor")
	static bool StripMeshToFirstPersonArms(USkeletalMesh* SkeletalMesh, float UpperArmCutoffZCm, float MinArmWeight);
};
