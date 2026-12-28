// Ruined City -- scripted gameplay smoke runner (Stage 5, solo-authored).
// Spawned by the `rc.smoke` console command. Walks the REAL game across ticks:
// boot state -> plaza reach -> tomb kill-credit -> vault -> alarm -> hold
// progress -> chain finish -> trap noise -> death -> checkpoint respawn.
// Every assertion logs SMOKE PASS/FAIL; the run ends with SMOKE RESULT and a
// clean process exit so headless runs terminate themselves.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCSmokeRunner.generated.h"

class ARCObjectiveManager;
class ARCCoachDirector;
class ARCPlayerCharacter;
class ARCSpawnDirector;
class URCNoiseSubsystem;
class URCSaveSubsystem;
class URCZombieSpawner;
class ARCZombieCharacter;

UCLASS(NotBlueprintable)
class MYPROJECT_API ARCSmokeRunner : public AActor
{
	GENERATED_BODY()

public:
	ARCSmokeRunner();
	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;

private:
	int32 Phase = -1;
	int32 PhaseTick = 0;
	int32 FailCount = 0;
	int32 CheckCount = 0;
	bool bChainFinished = false;

	void Check(bool bCond, const FString& Name);
	void EnterPhase(int32 NewPhase);
	void Finish();

	ARCPlayerCharacter* GetPlayer() const;
	void TeleportPlayer(const FVector& WorldLoc);

	UFUNCTION()
	void HandleChainFinished(FName ObjectiveId);
};

UCLASS(NotBlueprintable)
class MYPROJECT_API ARCInputProbeRunner : public AActor
{
	GENERATED_BODY()

public:
	ARCInputProbeRunner();
	virtual void Tick(float DeltaTime) override;

private:
	bool bInitialized = false;
	int32 Frames = 0;
	FRotator StartRotation = FRotator::ZeroRotator;
	FVector StartLocation = FVector::ZeroVector;
	float MaxAbsYawDegrees = 0.0f;
	float MaxAbsPitchDegrees = 0.0f;
	float MaxPositiveZCentimeters = 0.0f;
	float MaxUpVelocityCentimetersPerSecond = 0.0f;
};

UCLASS(NotBlueprintable)
class MYPROJECT_API ARCZombieMoveProbeRunner : public AActor
{
	GENERATED_BODY()

public:
	ARCZombieMoveProbeRunner();
	virtual void Tick(float DeltaTime) override;

private:
	int32 Frames = 0;
	bool bInitialized = false;
	TArray<TWeakObjectPtr<ARCZombieCharacter>> Zombies;
	TArray<FVector> StartLocations;
	TArray<float> MaxMoveCm;
};

UCLASS(NotBlueprintable)
class MYPROJECT_API ARCZombieChaseProbeRunner : public AActor
{
	GENERATED_BODY()

public:
	ARCZombieChaseProbeRunner();
	virtual void Tick(float DeltaTime) override;

private:
	int32 Frames = 0;
	bool bArmed = false;
	TWeakObjectPtr<ARCZombieCharacter> ProbeZombie;
	float StartDistanceCm = 0.0f;
	float MinDistanceCm = 0.0f;
	float MaxSpeedCmPerSecond = 0.0f;
	int32 LastStateValue = -1;
	int32 PlacementRadiusCm = 0;
	bool bEnteredChaseOrAttack = false;
};
