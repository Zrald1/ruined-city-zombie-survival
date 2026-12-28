// Ruined City -- spawn director (Stage 3, solo-authored).
// Solo mode: companion spawning is disabled; binds every zombie's OnZombieDied
// into the single kill-credit feed (objectives/HUD listen here), and runs the
// defend_bridge defense wave. HordeId attribution comes from the S2 spawner
// subsystem; wave kills report as DEFENSE so they never credit tomb quests.
// Corpse persistence: zombie bPersistCorpse already defaults true (verified).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCSpawnDirector.generated.h"

class ACharacter;
class AController;
class ARCCompanionCharacter;
class ARCZombieCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRCZombieDied,
	AActor*, Zombie, FName, HordeId, FVector, DeathLocation);

UCLASS()
class MYPROJECT_API ARCSpawnDirector : public AActor
{
	GENERATED_BODY()

public:
	ARCSpawnDirector();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Legacy squad body class, retained but unused in solo mode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Spawn")
	TSubclassOf<ACharacter> CompanionClass = nullptr;

	/** Defense-wave body class (default: the S2 zombie character). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Spawn")
	TSubclassOf<ARCZombieCharacter> ZombieClass = nullptr;

	/** Squad spawn ring radius around the player start (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Spawn")
	float SquadSpawnRadiusCm = 300.0f;

	/** Bind-sweep cadence for late-spawned zombies (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Spawn")
	float BindSweepInterval = 0.5f;

	/** Kill-credit feed: objectives/HUD/coach listen here. */
	UPROPERTY(BlueprintAssignable, Category = "RC|Spawn")
	FOnRCZombieDied OnZombieDied;

	/** defend_bridge hook: spawn Total zombies around Location, IntervalS apart. */
	UFUNCTION(BlueprintCallable, Category = "RC|Spawn")
	void TriggerDefenseWave(FVector Location, int32 Total, float IntervalS);

	/** Legacy rally hook; a no-op while solo mode has no companions. */
	UFUNCTION(BlueprintCallable, Category = "RC|Spawn")
	void RequestSquadRegroup();

	UFUNCTION(BlueprintPure, Category = "RC|Spawn")
	int32 GetLivingSquadCount() const;

	UFUNCTION(BlueprintPure, Category = "RC|Spawn")
	int32 GetDefenseAliveCount() const { return DefenseAlive; }

private:
	TArray<TWeakObjectPtr<APawn>> SquadClones;
	TSet<TWeakObjectPtr<ARCZombieCharacter>> BoundZombies;
	TMap<TWeakObjectPtr<ARCZombieCharacter>, FName> HordeMap;
	TSet<TWeakObjectPtr<ARCZombieCharacter>> WaveZombies;

	float BindTimer = 0.0f;
	FVector WaveLocation = FVector::ZeroVector;
	int32 WaveRemaining = 0;
	int32 DefenseAlive = 0;
	float WaveInterval = 6.0f;
	float WaveTimer = 0.0f;

	void SpawnSquad();
	void SweepBindings();
	void TickDefenseWave(float DeltaTime);
	void SpawnWaveZombie();

	UFUNCTION()
	void HandleZombieDied(ARCZombieCharacter* Zombie, AController* Killer, AActor* DamageCauser);

	UFUNCTION()
	void HandleZombieSound(EZombieSoundKind SoundKind);
};
