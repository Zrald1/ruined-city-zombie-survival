// Ruined City -- glowing grenade pickup dropped by killed zombies.
// Cloned from ARCAmmoPickup: floating orb, overlap with the player grants one
// grenade through URCWeaponComponent::AddGrenades. Warm orange/red so it reads
// as a different reward than the green ammo orb at a distance.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCGrenadePickup.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UPointLightComponent;

/** Floating glowing grenade orb: spin+bob, overlap -> +1 grenade, destroy. */
UCLASS()
class MYPROJECT_API ARCGrenadePickup : public AActor
{
	GENERATED_BODY()

public:
	ARCGrenadePickup();

	/** Grenades granted on pickup (one grenade). */
	UPROPERTY(EditDefaultsOnly, Category = "RC|Pickup", meta = (ClampMin = "1"))
	int32 GrenadesGranted = 1;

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
	 *  hand out a second grenade. */
	bool bCollected = false;
};
