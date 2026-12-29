// Ruined City -- glowing ammo pickup dropped by killed zombies.
// Overlapping it with the player auto-collects one magazine.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCAmmoPickup.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UPointLightComponent;

/** Floating glowing ammo orb: spin+bob, overlap -> +1 mag, destroy. */
UCLASS()
class MYPROJECT_API ARCAmmoPickup : public AActor
{
	GENERATED_BODY()

public:
	ARCAmmoPickup();

	/** Rounds granted on pickup (one magazine). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Pickup", meta = (ClampMin = "1"))
	int32 RoundsGranted = 30;

	virtual void Tick(float DeltaSeconds) override;
	virtual void NotifyActorBeginOverlap(AActor* OtherActor) override;

private:
	UPROPERTY()
	TObjectPtr<USphereComponent> Sphere = nullptr;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> OrbMesh = nullptr;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> Glow = nullptr;
	float BobPhase = 0.0f;
	/** One-time grant guard: a second overlap before Destroy settles must not
	 *  hand out a second magazine. */
	bool bCollected = false;
};
