// Ruined City -- thrown Mk2 grenade implementation. See RCGrenadeProjectile.h.
#include "RCGrenadeProjectile.h"

#include "RC.h"
#include "RCCameraManager.h"
#include "RCGameAudio.h"
#include "RCZombieCharacter.h"
#include "RCPlayerCharacter.h"

#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float GrenadeGravityZ = -980.0f;
	/** Impact speed (cm/s) above which a bounce plays its sfx/log. */
	constexpr float AudibleBounceSpeed = 120.0f;
	/** Below this normal-velocity the surface is treated as ground (no bounce). */
	constexpr float StickNormalSpeed = 55.0f;
	/** Blast visual timeline (s). */
	constexpr float FireballSeconds = 0.42f;
	constexpr float SmokeSeconds = 1.9f;
	constexpr float DebrisSeconds = 1.1f;
	constexpr int32 SmokePuffCount = 4;
	constexpr int32 DebrisSparkCount = 9;
	/** Multi-ray exposure sampling: rays per victim. */
	constexpr int32 ExposureRayCount = 9;
}

ARCGrenadeProjectile::ARCGrenadeProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GrenadeMesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(true);

	FlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BlastFlash"));
	FlashLight->SetupAttachment(Mesh);
	FlashLight->SetMobility(EComponentMobility::Movable);
	FlashLight->SetIntensity(0.0f);
	FlashLight->SetLightColor(FLinearColor(1.0f, 0.82f, 0.42f));
	FlashLight->SetAttenuationRadius(3000.0f);
	FlashLight->SetCastShadows(false);

	BlastSphere = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BlastSphere"));
	BlastSphere->SetupAttachment(Mesh);
	BlastSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BlastSphere->SetGenerateOverlapEvents(false);
	BlastSphere->SetCastShadow(false);
	BlastSphere->SetVisibility(false);

	FuseLeft = 3.0f;
}

void ARCGrenadeProjectile::Launch(const FVector& InVelocity, AActor* InThrower)
{
	Velocity = InVelocity;
	Thrower = InThrower;
	FuseLeft = FMath::Max(0.05f, FuseSeconds);
	AgeSeconds = 0.0f;
	RestTime = 0.0f;
	bResting = false;
	// Seed the safety net with the spawn point. If the hand is inside a wall or
	// the floor at release, Depenetrate lifts it out on the first tick and this
	// stays the fallback the ground rail can restore.
	LastSafeLocation = GetActorLocation();
	bHasSafeLocation = true;
	{
		// Lift out of any geometry the hand handed us right at launch, so the
		// very first sweep always starts in free space (a start-penetrating
		// sweep reports a flipped normal: observed "bounce 1 ... normal Z=-1"
		// at the launch point was exactly that, and it walked the grenade
		// through the floor).
		FVector Start = GetActorLocation();
		if (Depenetrate(Start))
		{
			SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
			LastSafeLocation = Start;
		}
		UE_LOG(LogRC, Display, TEXT("Grenade: launch position resolved to %s"),
			*GetActorLocation().ToCompactString());
	}

	if (UStaticMesh* Asset = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Game/RuinedCity/Weapons/SM_Mk2Grenade.SM_Mk2Grenade"))))
	{
		Mesh->SetStaticMesh(Asset);
	}
	FlashLight->SetAttenuationRadius(FlashRadiusCm);

	UE_LOG(LogRC, Display,
		TEXT("Grenade: launched at %s vel=%s fuse=%.2fs radius=%.0f inner=%.0f aim=%s"),
		*GetActorLocation().ToCompactString(), *Velocity.ToCompactString(),
		FuseLeft, BlastRadiusCm, InnerLethalRadiusCm,
		*GetActorForwardVector().ToCompactString());
}

// ============================================================================
// Physics: sphere-swept ballistic integration.
// A single-sphere sweep per tick against ECC_WorldStatic means the grenade can
// never tunnel through a wall at any frame rate (the sweep covers the whole
// frame delta), bounces with restitution ~0.35, loses tangential energy to
// friction, then rolls and finally rests on walkable ground. The fuse keeps
// ticking while it rests.
// ============================================================================

bool ARCGrenadeProjectile::IsPenetrating(const FVector& Pos) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// Blocking (not "touch") overlap against ECC_WorldStatic only: a pawn
	// standing on the launch point must never count as penetration.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RCGrenadePen), false, this);
	if (Thrower.IsValid())
	{
		Params.AddIgnoredActor(Thrower.Get());
	}
	if (AActor* OwnerActor = GetOwner())
	{
		Params.AddIgnoredActor(OwnerActor);
	}
	return World->OverlapBlockingTestByChannel(Pos, FQuat::Identity, ECC_WorldStatic,
		FCollisionShape::MakeSphere(FMath::Max(1.0f, CollisionRadiusCm)), Params);
}

bool ARCGrenadeProjectile::Depenetrate(FVector& InOutLocation) const
{
	const UWorld* World = GetWorld();
	if (!World || !IsPenetrating(InOutLocation))
	{
		return false;
	}
	const float R = FMath::Max(1.0f, CollisionRadiusCm);
	// Candidate escape directions. UPWARD comes first and carries the longest
	// probe: a start-penetrating sweep reports a flipped impact normal (the
	// observed `normal Z = -1`), so pushing along the reported normal drove the
	// grenade down through the floor. Lifting out is the only safe default
	// inside a room; the remaining directions handle a body buried in a wall.
	static const FVector Dirs[] = {
		FVector(0.0f, 0.0f, 1.0f),
		FVector(1.0f, 0.0f, 0.0f), FVector(-1.0f, 0.0f, 0.0f),
		FVector(0.0f, 1.0f, 0.0f), FVector(0.0f, -1.0f, 0.0f),
		FVector(0.0f, 0.0f, -1.0f)
	};
	static const float Distances[] = { 400.0f, 120.0f, 40.0f, 14.0f };
	constexpr int32 DirCount = 6;
	FVector Best = InOutLocation;
	bool bFound = false;
	float BestCost = TNumericLimits<float>::Max();
	for (const float Dist : Distances)
	{
		for (int32 I = 0; I < DirCount; ++I)
		{
			const FVector Candidate = InOutLocation + Dirs[I] * (R + Dist);
			// A freed spot must not leave the grenade floating over a void: it
			// needs solid floor below it within a sane drop. World-static only,
			// so a pawn standing there never counts as support.
			FHitResult Floor;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(RCGrenadeDepen), false, this);
			if (Thrower.IsValid())
			{
				Params.AddIgnoredActor(Thrower.Get());
			}
			const bool bGrounded = World->LineTraceSingleByObjectType(Floor, Candidate,
				Candidate - FVector(0.0f, 0.0f, 400.0f),
				FCollisionObjectQueryParams(ECC_WorldStatic), Params)
				&& Floor.ImpactNormal.Z >= 0.5f
				&& Candidate.Z - Floor.ImpactPoint.Z <= 250.0f;
			if (!bGrounded)
			{
				continue;
			}
			// Prefer the shallowest move that is both free and grounded; the
			// upward direction is tried first at each distance so a floor push
			// always wins over a sideways one.
			const float Cost = Dist + (I == 0 ? 0.0f : 8.0f) + (I == 5 ? 500.0f : 0.0f);
			if (Cost >= BestCost)
			{
				continue;
			}
			if (!IsPenetrating(Candidate))
			{
				Best = Candidate;
				BestCost = Cost;
				bFound = true;
			}
		}
		if (bFound)
		{
			break; // shallowest distance that works wins
		}
	}
	if (!bFound)
	{
		// Last resort: straight up by a clear margin so the fuse still runs in
		// open air instead of under the level.
		Best = InOutLocation + FVector(0.0f, 0.0f, R + 200.0f);
	}
	InOutLocation = Best;
	UE_LOG(LogRC, Display, TEXT("Grenade: depenetrated -> %s"), *Best.ToCompactString());
	return true;
}

void ARCGrenadeProjectile::ClampAboveGround(FVector& InOutLocation, bool& bOutGrounded) const
{
	bOutGrounded = false;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const float R = FMath::Max(1.0f, CollisionRadiusCm);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RCGrenadeGround), false, this);
	if (Thrower.IsValid())
	{
		Params.AddIgnoredActor(Thrower.Get());
	}
	// ---- Guard 1: embedded in world geometry (e.g. under the floor) ----
	// A downward trace cannot help here because the sphere centre is already
	// inside the surface. Lift it out first (upward search); if nothing frees
	// it, restore the last collision-free position so the grenade detonates
	// where the player last saw it instead of under the level.
	if (World->OverlapBlockingTestByChannel(InOutLocation, FQuat::Identity, ECC_WorldStatic,
		FCollisionShape::MakeSphere(R), Params))
	{
		FVector Lifted = InOutLocation;
		if (Depenetrate(Lifted))
		{
			InOutLocation = Lifted;
		}
		else if (bHasSafeLocation)
		{
			InOutLocation = LastSafeLocation;
		}
		return;
	}
	// ---- Guard 2: never sink below the floor directly beneath the sphere ----
	// The trace starts at the sphere centre (NOT above it): in a room a probe
	// from above would hit the ceiling first and shove the grenade out through
	// the roof. World-static only, so pawns are ignored.
	FHitResult Floor;
	if (!World->LineTraceSingleByObjectType(Floor, InOutLocation,
		InOutLocation - FVector(0.0f, 0.0f, 2500.0f),
		FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return; // nothing underneath: open air (or a hole in the level)
	}
	if (Floor.bStartPenetrating || Floor.ImpactNormal.Z < 0.5f)
	{
		return; // started inside geometry / grazing a wall: leave it alone
	}
	const float MinZ = Floor.ImpactPoint.Z + R + 0.5f;
	if (InOutLocation.Z < MinZ)
	{
		InOutLocation.Z = MinZ;
	}
	bOutGrounded = InOutLocation.Z <= MinZ + 1.0f;
}

bool ARCGrenadeProjectile::SweepAndBounce(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const float R = FMath::Max(1.0f, CollisionRadiusCm);

	// ---- 0. Never sweep from inside geometry ----
	// A start-penetrating sweep reports a flipped normal (observed: `normal
	// Z = -1` at the launch point inside the safe room), which then resolved the
	// sphere downward and dropped the grenade through the floor. Depenetrate
	// first (upward-first) so the sweep below always starts in free space.
	FVector From = GetActorLocation();
	Depenetrate(From);
	SetActorLocation(From, false, nullptr, ETeleportType::TeleportPhysics);

	const FVector Delta = Velocity * DeltaSeconds;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RCGrenadeSweep), false, this);
	// The thrower never blocks its own grenade.
	if (Thrower.IsValid())
	{
		Params.AddIgnoredActor(Thrower.Get());
	}
	if (AActor* OwnerActor = GetOwner())
	{
		Params.AddIgnoredActor(OwnerActor);
	}
	// World-static ONLY. Pawns (the thrower, zombies, the player) have no
	// collision response here, so a body standing on the launch point can never
	// produce a bogus hit, and the grenade passes through characters instead of
	// getting wedged inside a capsule.
	FCollisionObjectQueryParams ObjParams(ECC_WorldStatic);

	FHitResult Hit;
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(R);
	if (!World->SweepSingleByObjectType(Hit, From, From + Delta, FQuat::Identity, ObjParams, Sphere, Params)
		|| Hit.bStartPenetrating)
	{
		// Even after depenetration a start-penetrating hit can still come back
		// (thin geometry, moving platform): ignore that sweep entirely and just
		// advance, then let the ground rail below keep the grenade out of the floor.
		FVector Next = From + Delta;
		bool bGrounded = false;
		ClampAboveGround(Next, bGrounded);
		if (bGrounded && Next.Z < From.Z + 1.0f)
		{
			// Clamped onto the floor: kill the downward velocity instead of
			// rebuilding it every frame.
			Velocity.Z = FMath::Max(Velocity.Z, 0.0f);
		}
		// Below-world safety: never fall forever if the level has a hole.
		if (Next.Z < -20000.0f)
		{
			bResting = true;
			Velocity = FVector::ZeroVector;
		}
		SetActorLocation(Next, false, nullptr, ETeleportType::TeleportPhysics);
		return false;
	}

	const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
	if (Normal.IsNearlyZero())
	{
		return true; // degenerate normal: skip this hit rather than guess
	}
	const float VN = FVector::DotProduct(Velocity, Normal);
	const FVector Tangential = Velocity - Normal * VN;
	const bool bWalkable = Normal.Z >= 0.7f;

	// Resolve penetration: park the sphere centre one radius off the surface so
	// the next sweep starts outside the geometry (kills jitter and re-hits).
	FVector Resolved = Hit.Location + Normal * (R + 0.25f);
	// The floor rail has the final say: even a valid wall/floor hit must never
	// leave the sphere under the ground plane.
	bool bGrounded = false;
	ClampAboveGround(Resolved, bGrounded);
	SetActorLocation(Resolved, false, nullptr, ETeleportType::TeleportPhysics);

	if (VN >= 0.0f)
	{
		// Already separating (or sliding along): only friction applies.
		Velocity = Tangential * FMath::Max(0.0f, 1.0f - SurfaceFriction * 0.25f);
		return true;
	}

	const float ImpactSpeed = FMath::Abs(VN);
	if (ImpactSpeed < StickNormalSpeed || bWalkable)
	{
		// Low-speed tap or landing on walkable ground: kill the normal
		// component and keep (friction-damped) tangential sliding.
		Velocity = Tangential * FMath::Max(0.0f, 1.0f - SurfaceFriction);
		if (bWalkable)
		{
			bResting = false; // rolling, not yet asleep
			// Rolling spin: omega = (N x v) / r, converted to deg/s.
			const FVector Omega = FVector::CrossProduct(Normal, Tangential) / R;
			// SpinDegPerSec is an FRotator (Pitch=Y, Yaw=Z, Roll=X axis rates).
			SpinDegPerSec = FRotator(
				FMath::RadiansToDegrees(Omega.Y),
				FMath::RadiansToDegrees(Omega.Z),
				FMath::RadiansToDegrees(Omega.X));
		}
		return true;
	}

	// ---- Bounce: reflected normal velocity scaled by restitution, tangential
	//      kept minus friction. ~0.35 restitution on concrete/steel. ----
	const float E = FMath::Clamp(Restitution, 0.0f, 0.95f);
	const FVector Reflected = Tangential * FMath::Max(0.0f, 1.0f - SurfaceFriction)
		- Normal * (ImpactSpeed * E);
	Velocity = Reflected;
	++BouncesDone;

	// Bounce imparts spin proportional to the tangential velocity.
	const FVector BounceOmega = FVector::CrossProduct(Normal, Tangential) / R;
	SpinDegPerSec = FRotator(
		FMath::RadiansToDegrees(BounceOmega.Y),
		FMath::RadiansToDegrees(BounceOmega.Z),
		FMath::RadiansToDegrees(BounceOmega.X));

	if (ImpactSpeed >= AudibleBounceSpeed)
	{
		if (URCGameAudio* Audio = URCGameAudio::Get(World))
		{
			// Louder for a hard hit, capped so a wall volley never clips.
			Audio->Play2D(FName(TEXT("sfx_grenade_bounce")),
				FMath::Clamp(ImpactSpeed / 900.0f, 0.25f, 0.85f), 0.12f);
		}
		UE_LOG(LogRC, Display,
			TEXT("Grenade: bounce %d at %s impact=%.0fcm/s normal=%s vel=%s"),
			BouncesDone, *Hit.ImpactPoint.ToCompactString(), ImpactSpeed,
			*Normal.ToCompactString(), *Velocity.ToCompactString());
	}
	return true;
}

void ARCGrenadeProjectile::IntegratePhysics(float DeltaSeconds)
{
	if (bExploded)
	{
		return;
	}
	// Semi-implicit Euler with a sub-stepped sweep (max 1/60 s per step) so a
	// long frame hitch can still not tunnel and the bounce response stays sane.
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds / (1.0f / 60.0f)), 1, 8);
	const float Sub = DeltaSeconds / (float)Steps;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		if (bResting)
		{
			// Asleep on the ground: no integration, only a tiny settle check so
			// a nudge (knockback from another blast, etc.) wakes it back up.
			break;
		}
		Velocity.Z += GrenadeGravityZ * GravityScale * Sub;
		// Air drag: exponential decay, frame-rate independent.
		Velocity *= FMath::Max(0.0f, 1.0f - AirDrag * Sub);
		SweepAndBounce(Sub);

		// Hard rail after every step: the sphere centre can never end a step
		// below the floor beneath it, and can never stay embedded in world
		// geometry. This is what makes "exploded at Z = -2475" impossible.
		{
			FVector Here = GetActorLocation();
			const FVector Before = Here;
			bool bGroundedNow = false;
			ClampAboveGround(Here, bGroundedNow);
			if (!Here.Equals(Before, 0.1f))
			{
				SetActorLocation(Here, false, nullptr, ETeleportType::TeleportPhysics);
				if (!bLoggedGroundClamp)
				{
					bLoggedGroundClamp = true;
					UE_LOG(LogRC, Display,
						TEXT("Grenade: ground rail clamped %s -> %s"),
						*Before.ToCompactString(), *Here.ToCompactString());
				}
				if (Velocity.Z < 0.0f)
				{
					Velocity.Z = 0.0f;
				}
			}
		}
		// Remember the last collision-free spot (used if the sphere ever ends up
		// embedded in geometry, e.g. after a heavy frame hitch).
		{
			const FVector Now = GetActorLocation();
			if (!IsPenetrating(Now))
			{
				LastSafeLocation = Now;
				bHasSafeLocation = true;
			}
		}

		// Ground probe: when the sphere is sitting on walkable ground and the
		// remaining speed is under the sleep threshold, declare rest.
		const bool bOnGround = Velocity.SizeSquared2D() < FMath::Square(SleepSpeedCmS * 6.0f)
			&& FMath::Abs(Velocity.Z) < SleepSpeedCmS * 2.0f;
		if (bOnGround)
		{
			UWorld* World = GetWorld();
			FCollisionQueryParams Params(SCENE_QUERY_STAT(RCGrenadeRest), false, this);
			if (Thrower.IsValid())
			{
				Params.AddIgnoredActor(Thrower.Get());
			}
			if (AActor* OwnerActor = GetOwner())
			{
				Params.AddIgnoredActor(OwnerActor);
			}
			FHitResult Ground;
			const FVector Here = GetActorLocation();
			if (World && World->LineTraceSingleByObjectType(Ground,
				Here, Here - FVector(0.0f, 0.0f, CollisionRadiusCm + 8.0f),
				FCollisionObjectQueryParams(ECC_WorldStatic), Params)
				&& Ground.ImpactNormal.Z >= 0.7f)
			{
				// Rolling friction bleeds the horizontal speed while grounded.
				Velocity.X = FMath::FInterpTo(Velocity.X, 0.0f, Sub, RollingFriction);
				Velocity.Y = FMath::FInterpTo(Velocity.Y, 0.0f, Sub, RollingFriction);
				if (Velocity.SizeSquared() < FMath::Square(SleepSpeedCmS))
				{
					bResting = true;
					Velocity = FVector::ZeroVector;
					SpinDegPerSec = FRotator::ZeroRotator;
					UE_LOG(LogRC, Display, TEXT("Grenade: at rest at %s after %.2fs fuse=%.2fs left"),
						*GetActorLocation().ToCompactString(), AgeSeconds, FuseLeft);
				}
			}
		}
		if (bResting)
		{
			break;
		}
	}

	// ---- Spin: integrate the rotation (deg/s), damped while resting. ----
	if (!SpinDegPerSec.IsNearlyZero())
	{
		const float Damp = bResting ? FMath::Max(0.0f, 1.0f - 8.0f * DeltaSeconds) : 1.0f;
		AddActorWorldRotation(FRotator(SpinDegPerSec.Pitch * DeltaSeconds,
			SpinDegPerSec.Yaw * DeltaSeconds, SpinDegPerSec.Roll * DeltaSeconds));
		SpinDegPerSec *= Damp;
		if (SpinDegPerSec.IsNearlyZero(0.5f))
		{
			SpinDegPerSec = FRotator::ZeroRotator;
		}
	}
}

void ARCGrenadeProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bExploded)
	{
		UpdateBlastVisual(DeltaSeconds);
		return;
	}

	AgeSeconds += DeltaSeconds;
	IntegratePhysics(DeltaSeconds);

	FuseLeft -= DeltaSeconds;
	if (FuseLeft <= 0.0f)
	{
		Explode();
	}
}

// ============================================================================
// Blast
// ============================================================================

float ARCGrenadeProjectile::ComputeExposure(const FVector& Centre, const AActor* Target,
	const FVector& TargetCentre) const
{
	const UWorld* World = GetWorld();
	if (!World || !Target)
	{
		return 1.0f;
	}
	// Multi-ray exposure: sample points spread over the victim's volume (centre
	// plus 6 axis points plus 2 diagonals) and count how many are reachable
	// from the blast centre through world-static geometry. A victim inside a
	// house behind a wall throws 0 exposed rays -> 0 damage; one caught in a
	// doorway throws some -> partial. Each ray re-traces past a pawn hit so a
	// body standing between the blast and the victim never shields them (only
	// walls do), which is what the "overlap then trace several rays" pattern
	// in the UE forum thread does.
	float Extent = 45.0f;
	if (const ACharacter* Char = Cast<ACharacter>(Target))
	{
		if (const UCapsuleComponent* Capsule = Char->GetCapsuleComponent())
		{
			Extent = FMath::Max(30.0f, Capsule->GetScaledCapsuleRadius());
		}
	}
	const float HalfHeight = Cast<ACharacter>(Target) && Cast<ACharacter>(Target)->GetCapsuleComponent()
		? FMath::Max(60.0f, Cast<ACharacter>(Target)->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
		: 88.0f;

	static const FVector Dirs[ExposureRayCount] = {
		FVector(0.0f, 0.0f, 0.0f),
		FVector(1.0f, 0.0f, 0.0f), FVector(-1.0f, 0.0f, 0.0f),
		FVector(0.0f, 1.0f, 0.0f), FVector(0.0f, -1.0f, 0.0f),
		FVector(0.0f, 0.0f, 1.0f), FVector(0.0f, 0.0f, -1.0f),
		FVector(0.7f, 0.7f, 0.7f), FVector(-0.7f, -0.7f, -0.7f)
	};

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RCGrenadeExposure), false, this);
	int32 Exposed = 0;
	for (int32 I = 0; I < ExposureRayCount; ++I)
	{
		const FVector Dir = Dirs[I];
		const FVector Sample = TargetCentre
			+ FVector(Dir.X * Extent, Dir.Y * Extent, Dir.Z * HalfHeight);
		const FVector ToSample = Sample - Centre;
		const float Dist = ToSample.Size();
		if (Dist < 1.0f)
		{
			++Exposed;
			continue;
		}
		const FVector RayDir = ToSample / Dist;
		// Only ECC_WorldStatic (walls, floors, props) blocks: an object-type
		// filter excludes pawns entirely, so a body between the blast and the
		// victim never shields them -- walls do.
		FHitResult Hit;
		const bool bBlocked = World->LineTraceSingleByObjectType(Hit, Centre, Sample,
			FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		if (!bBlocked)
		{
			++Exposed;
		}
	}
	return FMath::Clamp((float)Exposed / (float)ExposureRayCount, 0.0f, 1.0f);
}

void ARCGrenadeProjectile::Explode()
{
	if (bExploded)
	{
		return;
	}
	bExploded = true;
	const FVector Centre = GetActorLocation();
	UWorld* World = GetWorld();
	Mesh->SetVisibility(false);

	if (URCGameAudio* Audio = URCGameAudio::Get(World))
	{
		Audio->Play2D(FName(TEXT("sfx_grenade_explosion")), 1.0f, 0.04f);
	}

	const float Radius = FMath::Max(1.0f, BlastRadiusCm);
	const float Inner = FMath::Clamp(InnerLethalRadiusCm, 0.0f, Radius);
	const float InnerRadius = FMath::Clamp(InnerGibRadiusCm, 0.0f, Radius);
	int32 Victims = 0;
	int32 BlastKills = 0;
	int32 GibbedCount = 0;
	int32 BlockedCount = 0;

	// ---- Blast damage: every pawn in the radius ----
	// Falloff: 1.0 inside Inner (lethal band), then a power curve to 0 at the
	// rim. Walls block (multi-ray exposure multiplies the damage), knockback
	// scales with the same value, and the thrower takes self-damage scaled by
	// SelfDamageScale instead of being skipped.
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || A == this)
		{
			continue;
		}
		const bool bZombie = A->IsA(ARCZombieCharacter::StaticClass());
		const bool bPlayer = A->IsA(ARCPlayerCharacter::StaticClass());
		if (!bZombie && !bPlayer)
		{
			continue;
		}
		if (bZombie && Cast<ARCZombieCharacter>(A)->IsDead())
		{
			continue;
		}
		// Aim the blast at the victim's torso, not the capsule bottom.
		FVector TargetCentre = A->GetActorLocation();
		if (const ACharacter* Char = Cast<ACharacter>(A))
		{
			TargetCentre.Z += Char->GetCapsuleComponent()
				? Char->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.35f : 20.0f;
		}
		const float Dist = FVector::Dist(TargetCentre, Centre);
		if (Dist > Radius)
		{
			continue;
		}
		// Falloff: flat 1.0 inside the lethal band, then a 1.6-power curve.
		float Falloff = 1.0f;
		if (Dist > Inner)
		{
			const float T = (Dist - Inner) / FMath::Max(1.0f, Radius - Inner);
			Falloff = FMath::Pow(FMath::Clamp(1.0f - T, 0.0f, 1.0f), 1.6f);
		}
		const float Exposure = ComputeExposure(Centre, A, TargetCentre);
		if (Exposure <= 0.0f)
		{
			++BlockedCount;
			continue; // fully shadowed by world geometry
		}
		const bool bSelf = (A == Thrower.Get());
		float Damage = MaxDamage * Falloff * Exposure;
		if (bPlayer)
		{
			Damage *= SelfDamageScale;
		}
		if (Damage <= 0.0f)
		{
			continue;
		}
		FVector Push = (TargetCentre - Centre);
		Push.Z = FMath::Max(Push.Z, 0.0f) * 0.4f;
		Push = Push.GetSafeNormal();
		if (Push.IsNearlyZero())
		{
			Push = FVector::UpVector;
		}
		// Blast context FIRST: the zombie's Die() runs inside ApplyDamage and
		// needs to know it was killed by an explosion (and whether it sits in
		// the inner gib band). Cleared right after so a survivor never carries
		// stale context into a later, unrelated death.
		ARCZombieCharacter* Zombie = bZombie ? Cast<ARCZombieCharacter>(A) : nullptr;
		if (Zombie)
		{
			Zombie->NotifyBlastIncoming(Centre, Radius, Dist <= InnerRadius && Falloff * Exposure >= 0.35f);
		}
		UGameplayStatics::ApplyDamage(A, Damage, Thrower.IsValid() ? Thrower->GetInstigatorController() : nullptr,
			Thrower.Get(), UDamageType::StaticClass());
		if (Zombie)
		{
			if (Zombie->IsDead())
			{
				++BlastKills;
				if (Zombie->IsGibbed())
				{
					++GibbedCount;
				}
			}
			Zombie->ClearBlastIncoming();
		}
		// Knockback: radial impulse scaled by falloff and exposure. Dead
		// zombies ignore it (corpse shove handles them); the player is shoved
		// too, which is the whole point of a realistic blast.
		if (ACharacter* Ch = Cast<ACharacter>(A))
		{
			if (UCharacterMovementComponent* Move = Ch->GetCharacterMovement())
			{
				const float K = FMath::Max(0.05f, (float)Falloff * Exposure);
				Move->AddImpulse((Push + FVector::UpVector * KnockbackUpShare).GetSafeNormal()
					* KnockbackImpulse * K, true);
			}
		}
		++Victims;
		UE_LOG(LogRC, Verbose,
			TEXT("Grenade: victim=%s dist=%.0f falloff=%.2f exposure=%.2f dmg=%.0f%s"),
			*A->GetName(), Dist, Falloff, Exposure, Damage, bSelf ? TEXT(" (self)") : TEXT(""));
	}

	if (bSpawnBlastScorch)
	{
		SpawnBlastScorch(Centre);
	}
	// One line per gib event with the victim count (lead's verification hook).
	if (GibbedCount > 0)
	{
		UE_LOG(LogRC, Display,
			TEXT("GrenadeGib: %d gibbed / %d blast-killed / %d damaged (inner=%.0f radius=%.0f) at %s"),
			GibbedCount, BlastKills, Victims, InnerRadius, Radius, *Centre.ToCompactString());
	}

	// ---- Camera shake: trauma + punch scaled by distance, once per blast ----
	if (World)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			if (!PC)
			{
				continue;
			}
			FVector ViewLoc = FVector::ZeroVector;
			FRotator ViewRot = FRotator::ZeroRotator;
			PC->GetPlayerViewPoint(ViewLoc, ViewRot);
			const float D = FVector::Dist(ViewLoc, Centre);
			const float K = FMath::Clamp(1.0f - D / FMath::Max(1.0f, ShakeRadiusCm), 0.0f, 1.0f);
			if (K <= 0.0f)
			{
				continue;
			}
			if (ARCCameraManager* CamMan = Cast<ARCCameraManager>(PC->PlayerCameraManager))
			{
				const float Trauma = FMath::Clamp(ShakeTrauma * FMath::Sqrt(K), 0.0f, 1.0f);
				CamMan->AddTrauma(Trauma);
				CamMan->AddPunch(6.0f * K);
			}
		}
	}

	// ---- Visual: fireball + flash light + smoke + debris ----
	if (Centre.Z < -100.0f)
	{
		// Loud diagnostic: a blast below the level origin means the grenade
		// escaped the playable space. The sweep + ground rail should make this
		// unreachable; if it ever fires, the numbers above say where it went.
		UE_LOG(LogRC, Warning,
			TEXT("Grenade: exploded BELOW the level at %s (ground rail failed)"), *Centre.ToCompactString());
	}
	BuildBlastVisuals();
	BlastTotal = FMath::Max(0.6f, FMath::Max(SmokeSeconds, DebrisSeconds));
	if (BlastSphere)
	{
		BlastSphere->SetVisibility(true);
		BlastSphere->SetWorldLocation(Centre);
		BlastSphere->SetWorldScale3D(FVector(0.3f));
	}
	FlashLeft = FMath::Max(0.01f, FlashDuration);
	BlastLeft = BlastTotal;
	FlashLight->SetWorldLocation(Centre);
	FlashLight->SetIntensity(FlashIntensity);

	// Seed the smoke puffs and debris sparks around the blast.
	for (int32 I = 0; I < SmokePuffCount; ++I)
	{
		FBlastPuff P;
		P.Pos = Centre + FMath::VRand() * FMath::FRandRange(20.0f, Radius * 0.18f);
		P.Vel = FMath::VRand() * FMath::FRandRange(60.0f, 200.0f)
			+ FVector::UpVector * FMath::FRandRange(90.0f, 220.0f);
		P.Age = 0.0f;
		P.Life = FMath::FRandRange(1.2f, SmokeSeconds);
		P.StartScale = FMath::FRandRange(0.7f, 1.1f);
		P.EndScale = FMath::FRandRange(3.2f, 5.0f);
		P.Rise = FMath::FRandRange(60.0f, 150.0f);
		Puffs.Add(P);
	}
	for (int32 I = 0; I < DebrisSparkCount; ++I)
	{
		FBlastSpark S;
		S.Pos = Centre + FMath::VRand() * FMath::FRandRange(10.0f, 60.0f);
		S.Vel = FMath::VRand() * FMath::FRandRange(500.0f, 1400.0f)
			+ FVector::UpVector * FMath::FRandRange(200.0f, 700.0f);
		S.Age = 0.0f;
		S.Life = FMath::FRandRange(0.45f, DebrisSeconds);
		S.Scale = FMath::FRandRange(0.05f, 0.16f);
		S.Spin = FMath::FRandRange(-720.0f, 720.0f);
		S.bAlive = true;
		Sparks.Add(S);
	}

	UE_LOG(LogRC, Display,
		TEXT("Grenade: exploded at %s radius=%.0f inner=%.0f victims=%d blocked=%d fuse=%.2fs"),
		*Centre.ToCompactString(), Radius, Inner, Victims, BlockedCount, FuseSeconds);
}

void ARCGrenadeProjectile::BuildBlastVisuals()
{
	if (bBlastVisualsBuilt)
	{
		return;
	}
	bBlastVisualsBuilt = true;
	UWorld* World = GetWorld();
	UStaticMesh* Sphere = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	UMaterialInterface* BaseMat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(),
		nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
	if (!Sphere)
	{
		return;
	}

	// ---- Fireball: the one expanding emissive sphere (kept from before). ----
	if (BaseMat && BlastSphere)
	{
		BlastSphere->SetStaticMesh(Sphere);
		BlastSphere->SetMaterial(0, BaseMat);
		BlastMID = BlastSphere->CreateAndSetMaterialInstanceDynamic(0);
		if (BlastMID)
		{
			const FLinearColor Hot(1.0f, 0.55f, 0.12f);
			BlastMID->SetVectorParameterValue(TEXT("Color"), Hot);
			BlastMID->SetVectorParameterValue(TEXT("EmissiveColor"), Hot);
			BlastMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 60.0f);
		}
	}

	// ---- Smoke puffs: grey, non-emissive, no collision, no shadows. ----
	SmokeMID = BaseMat ? UMaterialInstanceDynamic::Create(BaseMat, this) : nullptr;
	if (SmokeMID)
	{
		SmokeMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.15f, 0.14f));
		SmokeMID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor::Black);
		SmokeMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
	}
	DebrisMID = BaseMat ? UMaterialInstanceDynamic::Create(BaseMat, this) : nullptr;
	if (DebrisMID)
	{
		const FLinearColor Spark(1.0f, 0.62f, 0.20f);
		DebrisMID->SetVectorParameterValue(TEXT("Color"), Spark);
		DebrisMID->SetVectorParameterValue(TEXT("EmissiveColor"), Spark);
		DebrisMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 30.0f);
	}

	// Runtime visual pool: created on demand at the blast, attached under the
	// grenade root so they follow the actor's lifetime and location.
	auto MakePool = [this, Sphere](TArray<TObjectPtr<UStaticMeshComponent>>& Pool,
		UMaterialInstanceDynamic* Mat, int32 Count, const TCHAR* Prefix)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this,
				*FString::Printf(TEXT("%s_%d"), Prefix, I));
			C->SetMobility(EComponentMobility::Movable);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetGenerateOverlapEvents(false);
			C->SetCastShadow(false);
			C->SetStaticMesh(Sphere);
			if (Mat) { C->SetMaterial(0, Mat); }
			C->SetupAttachment(Mesh);
			AddInstanceComponent(C);
			C->RegisterComponent();
			C->SetVisibility(false);
			Pool.Add(C);
		}
	};
	MakePool(SmokePuffs, SmokeMID, SmokePuffCount, TEXT("BlastSmoke"));
	MakePool(DebrisBits, DebrisMID, DebrisSparkCount, TEXT("BlastDebris"));
}

void ARCGrenadeProjectile::SpawnBlastScorch(const FVector& Centre)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Ground under the blast: a scorch on a wall-mounted grenade is skipped
	// rather than pasted sideways. Same decal material the bullet holes use
	// (read-only reuse -- the weapon component owns it).
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RCGrenadeScorch), false, this);
	if (Thrower.IsValid())
	{
		Params.AddIgnoredActor(Thrower.Get());
	}
	// Trace DOWN from the blast centre only (never from above it: in a room a
	// probe from above hits the ceiling first and the scorch ends up on the
	// roof). World-static only, so a pawn standing there never takes the decal.
	FHitResult Floor;
	if (!World->LineTraceSingleByObjectType(Floor,
		Centre, Centre - FVector(0.0f, 0.0f, 400.0f),
		FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return;
	}
	if (Floor.bStartPenetrating || Floor.ImpactNormal.Z < 0.55f)
	{
		return; // embedded, or hit a wall instead of the floor
	}
	UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(),
		nullptr, TEXT("/Game/RuinedCity/Weapons/M_RC_BulletHole_Decal.M_RC_BulletHole_Decal")));
	if (!Mat)
	{
		return; // asset missing: silently skip (no per-blast warning spam)
	}
	FRotator Rot = (-Floor.ImpactNormal).Rotation();
	Rot.Roll = FMath::FRandRange(0.0f, 360.0f);
	const float HalfSize = FMath::Max(10.0f, BlastScorchSizeCm * 0.5f);
	UGameplayStatics::SpawnDecalAtLocation(World, Mat, FVector(HalfSize),
		Floor.ImpactPoint + Floor.ImpactNormal * 1.0f, Rot,
		FMath::Max(1.0f, BlastScorchLifeSpan));
}

void ARCGrenadeProjectile::UpdateBlastVisual(float DeltaSeconds)
{
	// ---- Flash light: fast linear decay to zero (dark after FlashDuration). ----
	if (FlashLeft > 0.0f)
	{
		FlashLeft = FMath::Max(0.0f, FlashLeft - DeltaSeconds);
		const float F = FlashLeft / FMath::Max(0.01f, FlashDuration);
		FlashLight->SetIntensity(FlashIntensity * F);
	}

	if (BlastLeft <= 0.0f)
	{
		Destroy();
		return;
	}
	BlastLeft = FMath::Max(0.0f, BlastLeft - DeltaSeconds);
	const float Age = BlastTotal - BlastLeft;

	// ---- Fireball: expands over FireballSeconds and hides. ----
	if (BlastSphere && BlastSphere->IsVisible())
	{
		const float T = FMath::Clamp(Age / FireballSeconds, 0.0f, 1.0f);
		const float Ease = 1.0f - FMath::Square(1.0f - T);
		const float Scale = FMath::Lerp(0.35f, (BlastRadiusCm * 0.9f) / 100.0f, Ease);
		BlastSphere->SetWorldScale3D(FVector(Scale));
		if (BlastMID)
		{
			BlastMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 60.0f * (1.0f - T));
		}
		if (T >= 1.0f)
		{
			BlastSphere->SetVisibility(false);
		}
	}

	// ---- Smoke puffs: drift up, expand, fade out. ----
	for (int32 I = 0; I < Puffs.Num() && I < SmokePuffs.Num(); ++I)
	{
		FBlastPuff& P = Puffs[I];
		UStaticMeshComponent* C = SmokePuffs[I];
		if (!C)
		{
			continue;
		}
		P.Age += DeltaSeconds;
		if (P.Age >= P.Life)
		{
			C->SetVisibility(false);
			continue;
		}
		const float T = P.Age / P.Life;
		P.Vel *= FMath::Max(0.0f, 1.0f - 1.6f * DeltaSeconds);
		P.Pos += P.Vel * DeltaSeconds + FVector::UpVector * P.Rise * DeltaSeconds;
		C->SetWorldLocation(P.Pos);
		C->SetWorldScale3D(FVector(FMath::Lerp(P.StartScale, P.EndScale, T)));
		if (!C->IsVisible())
		{
			C->SetVisibility(true);
		}
	}

	// ---- Debris sparks: ballistic, bounce-free, shrink to nothing. ----
	for (int32 I = 0; I < Sparks.Num() && I < DebrisBits.Num(); ++I)
	{
		FBlastSpark& S = Sparks[I];
		UStaticMeshComponent* C = DebrisBits[I];
		if (!C)
		{
			continue;
		}
		if (!S.bAlive)
		{
			continue;
		}
		S.Age += DeltaSeconds;
		if (S.Age >= S.Life)
		{
			S.bAlive = false;
			C->SetVisibility(false);
			continue;
		}
		S.Vel.Z += GrenadeGravityZ * DeltaSeconds;
		S.Pos += S.Vel * DeltaSeconds;
		const float T = S.Age / S.Life;
		const float Sc = S.Scale * (1.0f - T * T);
		C->SetWorldLocation(S.Pos);
		C->SetWorldRotation(FRotator(S.Spin * S.Age, S.Spin * S.Age * 0.7f, 0.0f));
		C->SetWorldScale3D(FVector(FMath::Max(0.01f, Sc)));
		if (!C->IsVisible())
		{
			C->SetVisibility(true);
		}
	}
}

// ============================================================================
// ARCGibChunk -- blast chunk prop. Spawned by ARCZombieCharacter::SpawnGibChunks
// for zombies killed inside the blast's inner radius. Position is the actor
// location set at spawn; the chunk flies, bounces off ECC_WorldStatic, rests,
// then sinks and destroys itself after its despawn window.
// ============================================================================

ARCGibChunk::ARCGibChunk()
{
	PrimaryActorTick.bCanEverTick = true;

	ChunkMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ChunkMesh"));
	RootComponent = ChunkMesh;
	// Collision is query-only against world geometry via the swept line trace in
	// Tick (same approach as the grenade itself), so a chunk can never shove the
	// player, a zombie or ragdoll debris around.
	ChunkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChunkMesh->SetGenerateOverlapEvents(false);
	ChunkMesh->SetCastShadow(true);
}

void ARCGibChunk::InitChunk(const FVector& InVelocity, const FVector& InSpinDegPerSec,
	float InDespawnSeconds, float InSinkSeconds, float InRestitution,
	int32 InMaxBounces, bool bInBoneChunk)
{
	ChunkVelocity = InVelocity;
	SpinDegPerSec = InSpinDegPerSec;
	DespawnSeconds = FMath::Max(1.0f, InDespawnSeconds);
	SinkSeconds = FMath::Max(0.1f, InSinkSeconds);
	Restitution = FMath::Clamp(InRestitution, 0.0f, 1.0f);
	MaxBounces = FMath::Max(0, InMaxBounces);
	BaseScale = GetActorScale3D();

	// A cube reads as a torn slab; a slightly flattened sphere reads as a wet
	// lump. Non-uniform scale from the spawner does the rest of the shaping.
	const bool bLump = FMath::FRand() < 0.45f;
	UStaticMesh* Asset = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		bLump ? TEXT("/Engine/BasicShapes/Sphere.Sphere")
		      : TEXT("/Engine/BasicShapes/Cube.Cube")));
	if (Asset)
	{
		ChunkMesh->SetStaticMesh(Asset);
	}
	if (UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(
		UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
	{
		ChunkMesh->SetMaterial(0, Mat);
		if (UMaterialInstanceDynamic* MID = ChunkMesh->CreateAndSetMaterialInstanceDynamic(0))
		{
			// Dark wet flesh red, or a bone-white accent. Deliberately emissive-
			// free (EmissiveStrength 0): chunks must read as dead meat, not loot.
			const FLinearColor Colour = bInBoneChunk
				? FLinearColor(0.72f, 0.68f, 0.56f, 1.0f)
				: FLinearColor(0.20f, 0.015f, 0.02f, 1.0f);
			MID->SetVectorParameterValue(TEXT("Color"), Colour);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor::Black);
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
		}
	}
}

void ARCGibChunk::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AgeSeconds += DeltaSeconds;

	// ---- Sink-out: the last SinkSeconds fade the chunk into the floor ----
	if (DespawnSeconds > 0.0f && AgeSeconds >= DespawnSeconds)
	{
		Destroy();
		return;
	}
	const float SinkLeft = DespawnSeconds - AgeSeconds;
	if (SinkLeft <= SinkSeconds)
	{
		const float T = FMath::Clamp(SinkLeft / SinkSeconds, 0.0f, 1.0f);
		// Shrink and drop: reads as the piece being absorbed, no fade needed.
		SetActorScale3D(BaseScale * FMath::Max(0.02f, T));
		AddActorWorldOffset(FVector(0.0f, 0.0f, -18.0f * DeltaSeconds));
		return;
	}

	if (!bResting)
	{
		ChunkVelocity.Z += GrenadeGravityZ * DeltaSeconds;
		const FVector Start = GetActorLocation();
		const FVector End = Start + ChunkVelocity * DeltaSeconds;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(RCGibChunk), false, this);
		FHitResult Hit;
		if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
		{
			// Bounce once or twice, losing energy to restitution + tangential
			// friction, then settle where it lands.
			const FVector Normal = Hit.ImpactNormal;
			const FVector Reflected = ChunkVelocity.MirrorByVector(Normal) * Restitution;
			const FVector Tangent = FVector::VectorPlaneProject(ChunkVelocity, Normal) * 0.55f;
			ChunkVelocity = Reflected + Tangent;
			SetActorLocation(Hit.ImpactPoint + Normal * 1.5f);
			++BouncesDone;
			if (BouncesDone > MaxBounces || ChunkVelocity.SizeSquared() < FMath::Square(60.0f))
			{
				bResting = true;
				ChunkVelocity = FVector::ZeroVector;
				SpinDegPerSec *= 0.2f;
			}
		}
		else
		{
			SetActorLocation(End);
		}
	}

	if (!SpinDegPerSec.IsNearlyZero())
	{
		AddActorLocalRotation(FRotator(SpinDegPerSec.Y * DeltaSeconds,
			SpinDegPerSec.Z * DeltaSeconds, SpinDegPerSec.X * DeltaSeconds));
		if (bResting)
		{
			SpinDegPerSec *= FMath::Max(0.0f, 1.0f - 6.0f * DeltaSeconds);
		}
	}
}
