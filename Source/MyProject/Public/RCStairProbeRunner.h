// Ruined City -- stair-walk verification probe (spawned by `rc.stairprobe`).
// Teleports the player pawn to the corner-market stair base, drives forward
// input along the stair climb direction and logs the z progression; PASS when
// the pawn reaches within 40 cm of the stair slab top. Server-side only.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

class AStaticMeshActor;
#include "RCStairProbeRunner.generated.h"

UCLASS(NotBlueprintable)
class MYPROJECT_API ARCStairProbeRunner : public AActor
{
	GENERATED_BODY()

public:
	ARCStairProbeRunner();
	virtual void Tick(float DeltaTime) override;

private:
	bool bArmed = false;
	bool bDone = false;
	int32 Frames = 0;

	/** World stand point at the stair base (mesh-local (22, 1, 6) cm). */
	FVector BasePoint = FVector::ZeroVector;
	/** Horizontal unit climb direction (mesh-local +Y through the actor rotation). */
	FVector ClimbDir = FVector::ForwardVector;
	/** World z of the stair slab top (mesh-local z 35.2 cm). */
	float SlabTopZ = 0.0f;
	/** Pawn capsule half height: actor z is the capsule centre, not the sole. */
	float CapsuleHalfHeightCm = 88.0f;

	float ElapsedSeconds = 0.0f;
	float NextLogTime = 0.0f;
	float MaxZ = 0.0f;

	void Arm();
	void ScanInterior(AStaticMeshActor* Market);
	void Finish(bool bPass, const FVector& PawnLoc, float SoleZ, float TimeSeconds);
};
