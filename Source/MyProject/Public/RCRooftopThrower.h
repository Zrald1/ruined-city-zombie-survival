// Ruined City -- rooftop thrower zombies (self-contained feature).
// User ask: at least 1 zombie on top of the buildings; when it sees the player
// it throws zombies straight at the player every 5 s (>= 3 zombies per throw)
// with a throwing animation; after a thrower dies it respawns 5 s later.
//
// Everything lives in this header + RCRooftopThrower.cpp: the subsystem is
// self-spawning (UWorldSubsystem, game worlds only), so no other source file
// changes. Roofs are discovered at runtime by downward traces over building
// static-mesh actors (landmark meshes contain "Skyscraper"; imported Tripo
// shells are the other buildings) -- no editor-only actor labels are used.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/SubclassOf.h"
#include "RCZombieCharacter.h"
#include "RCRooftopThrower.generated.h"

class AActor;
class AController;
class ARCThrowerZombie;
class UStaticMeshComponent;
class UWorld;

/**
 * ARCThrowerZombie -- the rooftop thrower pawn.
 * Reuses ARCZombieCharacter (mesh, visuals, TakeDamage, death/corpse path);
 * its AI/movement are stopped by the thrower subsystem right after spawn so
 * it stays planted on the roof, tumbling into a wind-up/attack pose when it
 * throws.
 */
UCLASS()
class MYPROJECT_API ARCThrowerZombie : public ARCZombieCharacter
{
	GENERATED_BODY()

public:
	ARCThrowerZombie();

	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;
};

/**
 * URCThrowerSubsystem -- discovers roof spots, spawns/respawns thrower
 * zombies and runs the 5 s throw cycle plus the ballistic thrown zombies.
 */
UCLASS()
class MYPROJECT_API URCThrowerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Master switch: disable to stop roof discovery + throwers entirely. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower")
	bool bThrowersEnabled = true;

	/** Seconds between throws while the thrower sees the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "0.5"))
	float ThrowIntervalS = 5.0f;

	/** Seconds after a thrower dies before it respawns on its roof. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "0.5"))
	float RespawnDelayS = 5.0f;

	/** Zombies thrown per throw (user ask: at least 3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "1"))
	int32 ZombiesPerThrow = 3;

	/** Thrower sees the player within this horizontal range (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "1000.0"))
	float SightRangeCm = 9000.0f;

	/** Line-of-sight trace cadence (s); cheap re-check, not per frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "0.05"))
	float SightPollIntervalS = 0.25f;

	/** Stack cap: no throws while more than this many zombies are alive. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "1"))
	int32 MaxAliveZombies = 200;

	/** Max roof spots (candidates are spread along the route, extras drop). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "1"))
	int32 MaxRoofSpots = 6;

	/** Valid roof height band above ground (cm: 5 m .. 35 m). Towers are
	 *  60-80 m, so lower terraces/ledges and the 8 m gas station roof qualify. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower")
	float RoofMinHeightCm = 500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower")
	float RoofMaxHeightCm = 3500.0f;

	/** Throw wind-up time before the zombies leave the hands (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "0.05"))
	float ThrowWindupS = 0.5f;

	/** Stagger between the zombies of one throw (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "0.0"))
	float ThrowStaggerS = 0.35f;

	/** Thrower visual scale (bigger than a normal zombie). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "1.0"))
	float ThrowerScale = 1.3f;

	/** Thrower HP scale applied on top of the kind pool (still gun-killable). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Thrower", meta = (ClampMin = "1.0"))
	float ThrowerHealthScale = 4.0f;

	/** Number of roof spots discovered (debug/validation). */
	UFUNCTION(BlueprintPure, Category = "RC|Thrower")
	int32 GetRoofSpotCount() const { return RoofSpots.Num(); }

	/** Index of every roof spot (debug). */
	UFUNCTION(BlueprintPure, Category = "RC|Thrower")
	TArray<FVector> GetRoofSpotLocations() const;

private:
	/** One discovered roof spot + its (respawnable) thrower. */
	struct FRCRoofSpot
	{
		FVector Location = FVector::ZeroVector;
		float GroundZ = 0.0f;
		TWeakObjectPtr<ARCThrowerZombie> Thrower;
		float NextThrowTime = -1.0f;
		float RespawnAtTime = -1.0f;
		bool bSawPlayer = false;
	};

	/** One zombie in flight (ballistic arc, then a normal chasing zombie). */
	struct FRCThrownZombie
	{
		TWeakObjectPtr<ARCZombieCharacter> Zombie;
		FVector Start = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
		float Elapsed = 0.0f;
		float Duration = 1.0f;
		float StartGroundZ = 0.0f;
		float TargetGroundZ = 0.0f;
		FRotator SpinRate = FRotator::ZeroRotator;
		bool bLanded = false;
	};

	TArray<FRCRoofSpot> RoofSpots;
	TArray<FRCThrownZombie> Flights;

	bool bStarted = false;
	bool bRoofsDiscovered = false;
	/** True once real in-band roof spots were found (fallback spots then get
	 *  replaced on the next retry). */
	bool bRoofBandFound = false;
	float DiscoverTimer = 0.0f;
	float NextDiscoveryTime = 0.0f;
	float NextZombieCountTime = 0.0f;
	int32 CachedAliveZombies = 0;

	/** Subsystem owns a lightweight ticking actor so no other file needs to. */
	UPROPERTY()
	TObjectPtr<AActor> TickHost = nullptr;

	/** Hidden actor used as the thrower attack target (wind-up aim point). */
	UPROPERTY()
	TObjectPtr<AActor> ThrowTarget = nullptr;

	/** Pending wind-up -> fling handoff. */
	TWeakObjectPtr<ARCThrowerZombie> PendingFireThrower;
	FVector PendingFireTarget = FVector::ZeroVector;
	FTimerHandle PendingFireTimer;
	FTimerHandle TickHandle;

	/** -RCThrowerProbe: 20 s after start, log every thrower and force one throw
	 *  at the player even without line of sight (diagnostic flag). */
	bool bProbeArmed = false;
	bool bProbeDone = false;
	float ProbeAtTime = 20.0f;

	void DiscoverRoofs();
	void RunProbe();
	void UpdateFromTick(float DeltaSeconds);
	void TickThrowers(float DeltaSeconds);
	void TickFlights(float DeltaSeconds);
	void EnsureThrower(FRCRoofSpot& Spot, bool bRespawn);
	void HandleThrowerDied(FRCRoofSpot& Spot);
	void StartThrow(FRCRoofSpot& Spot, const FVector& TargetLocation, float Now);
	void FireThrownZombiesNow();
	void FireThrownZombies(ARCThrowerZombie* Thrower, const FVector& TargetLocation);
	void LandZombie(FRCThrownZombie& Flight);
	ARCThrowerZombie* SpawnThrowerActor(const FVector& Location);
	void SuppressThrowerAI(ARCThrowerZombie* Thrower) const;
	bool HasLineOfSight(ARCThrowerZombie* Thrower, const APawn* Player) const;
/** Landing-spot search for a thrown zombie. Rejects any candidate (and any
	 *  validator-nudged result) closer than the hard player floor, so a body
	 *  never materialises on top of the player. */
	bool FindLandingSpot(const FVector& Desired, const FVector& Start, FVector& OutGround) const;
	AActor* EnsureThrowTarget();
	FVector GetPlayerLocationForThrow() const;
	FVector GetThrowOrigin(const ARCThrowerZombie* Thrower) const;
	int32 CountAliveZombies();
	static void FaceYaw(AActor* Actor, const FVector& Direction);
};
