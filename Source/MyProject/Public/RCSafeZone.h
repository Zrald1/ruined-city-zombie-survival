// Ruined City -- safe zone: zombies can never attack a pawn inside it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCSafeZone.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UTextRenderComponent;

/** Axis-aligned sanctuary volume with a visible beacon pillar. */
UCLASS()
class MYPROJECT_API ARCSafeZone : public AActor
{
	GENERATED_BODY()

public:
	ARCSafeZone();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|SafeZone")
	TObjectPtr<UBoxComponent> Zone = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|SafeZone")
	TObjectPtr<UStaticMeshComponent> Beacon = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|SafeZone")
	TObjectPtr<UPointLightComponent> BeaconLight = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|SafeZone")
	TObjectPtr<UTextRenderComponent> Label = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|SafeZone")
	FVector ZoneExtent = FVector(800.0f, 800.0f, 350.0f);

	/** Slow yaw spin of the beam mesh, degrees per second (pure VFX). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|SafeZone|Beacon")
	float BeamSpinDegreesPerSec = 9.0f;

	/** Height of the floating "SAFE ZONE" label above the beacon base. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|SafeZone|Beacon")
	float LabelHeight = 620.0f;

	/** True if the actor's location falls inside any live safe zone. */
	static bool IsSafeFromZombies(const AActor* Actor);

private:
	/** Accumulated beam yaw for the slow spin (pure VFX). */
	float BeamYaw = 0.0f;
};
