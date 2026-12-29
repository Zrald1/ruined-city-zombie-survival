// Ruined City -- thrown Mk2 grenade: sphere-swept ballistic physics (gravity,
// restitution ~0.35, friction, rolling, spin, rest-on-ground, no tunnelling),
// ~3 s fuse from release, line-of-sight (multi-ray) blast damage with a lethal
// inner radius, knockback for everyone including the thrower, and an engine-
// primitive blast visual (flash light, fireball, smoke, debris, camera shake).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCGrenadeProjectile.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

/**
 * One physical flesh chunk thrown out by an inner-radius blast.
 * Poseable-mesh zombies cannot simulate physics or be dismembered, so gibbing
 * is a chunk burst: these small rigid props fly outward, bounce off world
 * geometry, come to rest, then sink and destroy themselves. Deliberately plain
 * (no skeletal work) so a whole horde can gib without touching the anim layer.
 */
UCLASS()
class MYPROJECT_API ARCGibChunk : public AActor
{
	GENERATED_BODY()

public:
	ARCGibChunk();

	/**
	 * Launch the chunk (called by ARCZombieCharacter::SpawnGibChunks). Actor
	 * scale must be set by the spawner first -- it is remembered so the
	 * sink-out shrinks from it. bInBoneChunk selects the bone-white accent
	 * material instead of dark flesh red.
	 */
	void InitChunk(const FVector& InVelocity, const FVector& InSpinDegPerSec,
		float InDespawnSeconds, float InSinkSeconds, float InRestitution,
		int32 InMaxBounces, bool bInBoneChunk);
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ChunkMesh = nullptr;

	FVector ChunkVelocity = FVector::ZeroVector;
	FVector SpinDegPerSec = FVector::ZeroVector;
	float DespawnSeconds = 16.0f;
	float SinkSeconds = 3.0f;
	float Restitution = 0.34f;
	int32 MaxBounces = 2;
	int32 BouncesDone = 0;
	float AgeSeconds = 0.0f;
	bool bResting = false;
	/** Scale at launch; the sink-out shrinks toward zero from this. */
	FVector BaseScale = FVector::OneVector;
};

UCLASS()
class MYPROJECT_API ARCGrenadeProjectile : public AActor
{
	GENERATED_BODY()

public:
	ARCGrenadeProjectile();

	virtual void Tick(float DeltaSeconds) override;

	/** Throw the grenade. Instigator may be null (no self-damage attribution). */
	void Launch(const FVector& Velocity, AActor* InThrower);

	// ---- Tuning (copied from the weapon component at launch) ----
	/** Fuse (s) counted from release (not from the button press). */
	float FuseSeconds = 3.0f;
	/** Blast radius (cm): damage falls to zero at this distance. 10 m. */
	float BlastRadiusCm = 1000.0f;
	/** Inner lethal radius (cm): full damage inside it. 4 m. */
	float InnerLethalRadiusCm = 400.0f;
	float MaxDamage = 300.0f;
	/** Player self-damage multiplier inside the blast (0.5 = half). */
	float SelfDamageScale = 0.5f;
	float FlashIntensity = 400000.0f;
	float FlashDuration = 0.12f;
	float FlashRadiusCm = 3000.0f;
	/** Collision sphere radius (cm) used for the swept collision. */
	float CollisionRadiusCm = 6.0f;
	/** Bounciness on world geometry (0.35 = steel-cased grenade on concrete). */
	float Restitution = 0.35f;
	/** Tangential velocity kept per bounce (Coulomb-ish wall friction). */
	float SurfaceFriction = 0.42f;
	/** Ground contact friction applied per second while rolling. */
	float RollingFriction = 2.6f;
	/** Impact speed (cm/s) below which a bounce just sticks instead of bouncing. */
	float RestSpeedCmS = 70.0f;
	/** Speed (cm/s) below which a nearly-stopped grenade is declared at rest. */
	float SleepSpeedCmS = 24.0f;
	/** Air drag per second (1/s) applied to the flight velocity. */
	float AirDrag = 0.06f;
	/** World-gravity scale (1 = -980 cm/s^2). */
	float GravityScale = 1.0f;
	/** Knockback impulse magnitude at the blast centre (cm/s of added velocity). */
	float KnockbackImpulse = 900.0f;
	/** Upward share of the knockback impulse. */
	float KnockbackUpShare = 0.35f;
	/** Camera-shake trauma at the blast centre (falls off with distance). */
	float ShakeTrauma = 0.85f;
	/** Max distance (cm) the blast still shakes the camera at. */
	float ShakeRadiusCm = 2400.0f;

	// ---- Blast gibbing (zombie death handling lives in RCZombieCharacter) ----
	/** Zombies killed inside this radius are blown apart into ARCGibChunk
	 *  pieces instead of collapsing. Outside it they keep the normal corpse
	 *  collapse, shoved away from the blast. */
	float InnerGibRadiusCm = 400.0f;
	/** Scorch mark on the ground under the blast (uses the bullet-hole decal
	 *  material; silently skipped when that asset is missing). */
	bool bSpawnBlastScorch = true;
	float BlastScorchSizeCm = 260.0f;
	float BlastScorchLifeSpan = 30.0f;

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh = nullptr;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> FlashLight = nullptr;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BlastSphere = nullptr;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BlastMID = nullptr;
	/** Grey smoke puffs (engine sphere, only during the blast). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SmokePuffs;
	/** Bright debris sparks (shared emissive MID). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> DebrisBits;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SmokeMID = nullptr;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DebrisMID = nullptr;
	/** Built once in Launch (fireball + smoke + debris materials). */
	bool bBlastVisualsBuilt = false;

	FVector Velocity = FVector::ZeroVector;
	/** Spin (deg/s) around the grenade's local axes; driven by bounces/roll. */
	FRotator SpinDegPerSec = FRotator::ZeroRotator;
	float FuseLeft = 0.0f;
	float FlashLeft = 0.0f;
	float BlastLeft = 0.0f;
	/** Total blast-visual lifetime (s); the actor dies when it runs out. */
	float BlastTotal = 0.0f;
	int32 BouncesDone = 0;
	bool bExploded = false;
	/** True while resting on a walkable surface (no bounce, fuse keeps running). */
	bool bResting = false;
	float AgeSeconds = 0.0f;
	float RestTime = 0.0f;
	/** Last known collision-free position (updated whenever the sphere sits in
	 *  free space). The ground rail falls back to this when the sphere ends up
	 *  embedded in world geometry, so the fuse can never run underground. */
	FVector LastSafeLocation = FVector::ZeroVector;
	bool bHasSafeLocation = false;
	/** One-shot log guard so the ground rail reports itself once, not per tick. */
	bool bLoggedGroundClamp = false;

	// Smoke/debris particle state (plain arrays, parallel to the pools).
	struct FBlastPuff
	{
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 1.0f;
		float StartScale = 1.0f;
		float EndScale = 3.0f;
		float Rise = 0.0f;
	};
	TArray<FBlastPuff> Puffs;
	struct FBlastSpark
	{
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 1.0f;
		float Scale = 1.0f;
		float Spin = 0.0f;
		bool bAlive = true;
	};
	TArray<FBlastSpark> Sparks;

	TWeakObjectPtr<AActor> Thrower;

	void BuildBlastVisuals();
	/** Integrate the flight: gravity, sweep against world geometry, bounce,
	 *  friction, rolling and rest. Called once per tick before the fuse. */
	void IntegratePhysics(float DeltaSeconds);
	/** One sphere sweep plus bounce response; returns true when it hit. */
	bool SweepAndBounce(float DeltaSeconds);
	/** True when the collision sphere at Pos already overlaps blocking
	 *  world-static geometry (a "start penetrating" sweep condition). */
	bool IsPenetrating(const FVector& Pos) const;
	/** Push the sphere out of world geometry it starts inside. Candidates are
	 *  tried UPWARD first: a start-penetrating sweep reports a flipped normal,
	 *  and resolving along that normal is what drove the grenade down through
	 *  the floor. Returns true when the location was moved. */
	bool Depenetrate(FVector& InOutLocation) const;
	/** Safety rail: keep the grenade above the floor beneath it, so the fuse
	 *  can never run underground no matter what the sweep did. Ceiling-safe:
	 *  it traces DOWN from the sphere centre, never from above the grenade
	 *  (a probe from above a room would hit the ceiling first and shove the
	 *  grenade out of the building). Falls back to LastSafeLocation when the
	 *  sphere is embedded in world geometry. */
	void ClampAboveGround(FVector& InOutLocation, bool& bOutGrounded) const;
	void Explode();
	void UpdateBlastVisual(float DeltaSeconds);
	void SpawnBlastScorch(const FVector& Centre);
	/** 0..1 line-of-sight exposure of a point from the blast centre (multi-ray). */
	float ComputeExposure(const FVector& Centre, const AActor* Target, const FVector& TargetCentre) const;
};
