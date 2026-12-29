// Ruined City -- rooftop thrower zombies (implementation).
// Self-contained: roof discovery by downward traces over building static
// meshes (Skyscraper landmarks + Tripo shells), roof thrower spawn/respawn,
// 5 s throw cycle (wind-up then 3 ballistic tumbling zombies), landing into a
// validated ground spot that becomes a normal chasing ARCZombieCharacter.
#include "RCRooftopThrower.h"

#include "RC.h"
#include "RCPlayerCharacter.h"
#include "RCZombieAIController.h"
#include "RCZombieSpawner.h" // LogSpawnProximity telemetry (one shared log line).
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

// ---- Tunables (compiled defaults; the UPROPERTYs above mirror them) --------
namespace
{
	constexpr float RCThrowGravityCmS2 = 980.0f;
	constexpr float RCThrowerCapsuleRadius = 34.0f;
	constexpr float RCThrowerCapsuleHalfHeight = 88.0f;
	constexpr float RCThrowerRoofClearanceCm = 40.0f;
	constexpr float RCThrowerMinRoofGapCm = 2500.0f;
	constexpr float RCThrowLandDeltaZCm = 30.0f;
	constexpr float RCThrowLandMinZ = -200.0f;
	constexpr float RCThrowAimSpreadCm = 110.0f;
	constexpr float RCThrowSpreadSideCm = 75.0f;
	/** Hard player-clearance floor for a thrown zombie's landing point (cm):
	 *  the throw is aimed at the player, so without this the landing point can
	 *  be inside melee range (it read as "a zombie spawned into me"). Raised
	 *  to 30 m -- the same minimum as the wave spawn ring -- so a thrown body
	 *  can never materialise inside 30 m of the player; the offset rings in
	 *  FindLandingSpot below reach 30-40 m so floored throws still land. */
	constexpr float RCThrowMinPlayerDistCm = 3000.0f;

	/** Building meshes live under this content folder (skyscraper landmarks,
	 *  the 8 m gas station, enterable SM_Struct_N and the Tripo shells). */
	const TCHAR* const RCThrowerBuildingPathToken = TEXT("/Game/RuinedCity/Buildings/");
}

// ---- ARCThrowerZombie -----------------------------------------------------
ARCThrowerZombie::ARCThrowerZombie()
{
	// Planted on the roof: no ambient groans, no corpse clean-up window
	// (subsystem polls IsDead() for the respawn timer).
	bAutoGroan = false;
}

float ARCThrowerZombie::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	// Rooftop thrower: eat the shot, never the impulse (CharacterMovement
	// would otherwise slide it off the ledge). Damage still goes through
	// ARCZombieCharacter::TakeDamage (death, gibs, drops, kill credit).
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

// ---- URCThrowerSubsystem: lifecycle ----------------------------------------
void URCThrowerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	RoofSpots.Reset();
	Flights.Reset();
	bStarted = false;
	bRoofsDiscovered = false;
	bRoofBandFound = false;
	DiscoverTimer = 0.0f;
	NextDiscoveryTime = 0.0f;
	NextZombieCountTime = 0.0f;
	CachedAliveZombies = 0;
}

void URCThrowerSubsystem::Deinitialize()
{
	if (TickHost)
	{
		TickHost->SetActorTickEnabled(false);
		TickHost->Destroy();
		TickHost = nullptr;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	Flights.Reset();
	RoofSpots.Reset();
	Super::Deinitialize();
}

void URCThrowerSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.IsGameWorld() || bStarted || !bThrowersEnabled)
	{
		return;
	}
	bStarted = true;
	// Roof discovery runs on a timer (game world only); roofs can exist only
	// after the streaming level actors are placed, and a 2 s retry covers
	// late-loaded building actors.
	NextDiscoveryTime = 0.0f;
	// A ticking helper actor owns the frame loop so the subsystem itself stays
	// a plain UWorldSubsystem (no tickable boilerplate in the header).
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	TickHost = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (TickHost)
	{
		TickHost->PrimaryActorTick.bCanEverTick = true;
		TickHost->PrimaryActorTick.TickInterval = 0.0f;
		TickHost->SetActorTickEnabled(true);
		TickHost->SetActorHiddenInGame(true);
		TickHost->SetActorEnableCollision(false);
	}
	// UpdateFromTick takes a delta payload, so bind it through FTimerDelegate
	// (the plain SetTimer(UObject*, TMethodPtr) overload only takes void()).
	FTimerDelegate TickDelegate;
	TickDelegate.BindUObject(this, &URCThrowerSubsystem::UpdateFromTick, 0.05f);
	InWorld.GetTimerManager().SetTimer(TickHandle, TickDelegate, 0.05f, true, 0.0f);
	// Diagnostic flag: -RCThrowerProbe (from the command line / editor executable).
	bProbeArmed = FParse::Param(FCommandLine::Get(), TEXT("RCThrowerProbe"));
	ProbeAtTime = InWorld.GetTimeSeconds() + 20.0f;
	bProbeDone = false;
	UE_LOG(LogRC, Log, TEXT("Thrower: subsystem started (throw every %.1f s, %d per throw, respawn %.1f s%s)."),
		ThrowIntervalS, ZombiesPerThrow, RespawnDelayS, bProbeArmed ? TEXT(", probe in 20 s") : TEXT(""));
}

void URCThrowerSubsystem::UpdateFromTick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || !bThrowersEnabled)
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	// Roof discovery retries until building actors exist (streaming/level
	// setup can finish after the subsystem starts): 1 s cadence, stop once a
	// band of real roof spots is found (the guaranteed fallback means the list
	// is never empty, so only a real band hit ends the retries).
	if (!bRoofsDiscovered)
	{
		DiscoverTimer -= DeltaSeconds;
		if (DiscoverTimer <= 0.0f)
		{
			DiscoverTimer = 1.0f;
			NextDiscoveryTime = Now;
			DiscoverRoofs();
		}
	}
	TickThrowers(DeltaSeconds);
	TickFlights(DeltaSeconds);
	if (bProbeArmed && !bProbeDone && Now >= ProbeAtTime)
	{
		bProbeDone = true;
		RunProbe();
	}
}

void URCThrowerSubsystem::RunProbe()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	UE_LOG(LogRC, Log, TEXT("Thrower: PROBE at %.1f s - spots=%d player=%s"),
		World->GetTimeSeconds(), RoofSpots.Num(),
		Player ? *Player->GetActorLocation().ToCompactString() : TEXT("none"));
	int32 Index = 0;
	for (FRCRoofSpot& Spot : RoofSpots)
	{
		ARCThrowerZombie* Thrower = Spot.Thrower.Get();
		const bool bValid = IsValid(Thrower);
		const bool bAlive = bValid && !Thrower->IsDead();
		const bool bSees = bAlive ? HasLineOfSight(Thrower, Player) : false;
		const FVector Loc = bValid ? Thrower->GetActorLocation() : FVector::ZeroVector;
		UE_LOG(LogRC, Log,
			TEXT("Thrower: PROBE spot %d roof=%s thrower=%s alive=%d seesPlayer=%d seesFlag=%d nextThrow=%.1f respawnAt=%.1f."),
			Index++, *Spot.Location.ToCompactString(), *Loc.ToCompactString(),
			bAlive ? 1 : 0, bSees ? 1 : 0, Spot.bSawPlayer ? 1 : 0,
			Spot.NextThrowTime, Spot.RespawnAtTime);
		// Force one throw at the player even without line of sight.
		if (bAlive && Index == 1 && IsValid(Player))
		{
			UE_LOG(LogRC, Log, TEXT("Thrower: PROBE forcing a throw from spot 0 at the player."));
			Spot.bSawPlayer = true;
			Spot.NextThrowTime = World->GetTimeSeconds() + FMath::Max(0.5f, ThrowIntervalS);
			StartThrow(Spot, Player->GetActorLocation(), World->GetTimeSeconds());
		}
	}
}

int32 URCThrowerSubsystem::CountAliveZombies()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	const float Now = World->GetTimeSeconds();
	if (Now < NextZombieCountTime)
	{
		return CachedAliveZombies;
	}
	NextZombieCountTime = Now + 1.0f;
	int32 Alive = 0;
	for (TActorIterator<ARCZombieCharacter> It(World); It; ++It)
	{
		const ARCZombieCharacter* Z = *It;
		if (Z && !Z->IsDead())
		{
			++Alive;
		}
	}
	CachedAliveZombies = Alive;
	return Alive;
}

FVector URCThrowerSubsystem::GetThrowOrigin(const ARCThrowerZombie* Thrower) const
{
	if (!Thrower)
	{
		return FVector::ZeroVector;
	}
	FVector Origin = Thrower->GetActorLocation();
	if (const UCapsuleComponent* Capsule = Thrower->GetComponentByClass<UCapsuleComponent>())
	{
		Origin = Capsule->GetComponentLocation();
	}
	return Origin + FVector(0.0f, 0.0f, 70.0f) + Thrower->GetActorForwardVector() * 45.0f;
}

void URCThrowerSubsystem::FaceYaw(AActor* Actor, const FVector& Direction)
{
	if (!Actor)
	{
		return;
	}
	FVector Flat = Direction;
	Flat.Z = 0.0f;
	if (Flat.SizeSquared() < 1.0f)
	{
		return;
	}
	Actor->SetActorRotation(FRotator(0.0f, Flat.Rotation().Yaw, 0.0f));
}

// ---- Roof discovery -------------------------------------------------------
void URCThrowerSubsystem::DiscoverRoofs()
{
	UWorld* World = GetWorld();
	if (!World || RoofSpots.Num() >= MaxRoofSpots)
	{
		return;
	}
	// Retries only happen while no in-band roof was found: drop the fallback
	// spots (and any thrower standing on one) so real roofs can take over.
	if (!bRoofBandFound)
	{
		for (const FRCRoofSpot& Old : RoofSpots)
		{
			if (ARCThrowerZombie* OldThrower = Old.Thrower.Get())
			{
				OldThrower->Destroy();
			}
		}
		RoofSpots.Reset();
	}
	const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	const FVector PlayerLoc = Player ? Player->GetActorLocation() : FVector::ZeroVector;
	struct FCandidate { FVector Loc; float GroundZ; float Score; float Height; float Penalty; };
	TArray<FCandidate> Candidates;          // in the 5-35 m roof band
	TArray<FCandidate> FallbackCandidates;  // outside the band: last-resort spots
	int32 NumBuildings = 0;
	int32 NumNoHit = 0;
	int32 NumTooLow = 0;
	int32 NumTooHigh = 0;
	int32 NumBlocked = 0;
	int32 NumNoGround = 0;

	FCollisionQueryParams Params(FName(TEXT("RCThrowerRoof")), false);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(
		RCThrowerCapsuleRadius, RCThrowerCapsuleHalfHeight);
	// 5x5 probe grid: hollow Tripo shells and 60-80 m towers need ledges/lower
	// terraces, not only the single top-centre hit.
	const float GridFrac[5] = { -0.38f, -0.19f, 0.0f, 0.19f, 0.38f };

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || A->IsA(APawn::StaticClass()))
		{
			continue;
		}
		UStaticMeshComponent* SMC = A->GetComponentByClass<UStaticMeshComponent>();
		if (!SMC || !SMC->IsRegistered())
		{
			continue;
		}
		const UStaticMesh* SM = SMC->GetStaticMesh();
		if (!SM)
		{
			continue;
		}
		// Filter by the MESH ASSET PATH: SM_RuinedSkyscraper /
		// SM_AbandonedSkyscraper / SM_AbandonedGasStation (8 m),
		// SM_Struct_N enterables and the Tripo shells (Apartment, Collapsed,
		// Hotel, Office, Shops, Skyscraper, Townhouse, Warehouse) all live
		// under /Game/RuinedCity/Buildings. No editor actor labels are used.
		const FString MeshPath = SM->GetPathName();
		if (!MeshPath.Contains(RCThrowerBuildingPathToken))
		{
			continue;
		}
		++NumBuildings;
		const FVector Base = SMC->GetComponentLocation();
		const FVector Ext = SMC->Bounds.BoxExtent;
		if (Ext.Z < 50.0f)
		{
			continue; // flat / degenerate mesh: cannot hold a thrower
		}
		const float TopZ = Base.Z + Ext.Z + 150.0f;
		const float BottomZ = Base.Z - Ext.Z - 150.0f;
		// Ground probe ignores this building (and any pawn) so the roof height
		// is measured against the real terrain under it, not its own floors.
		FCollisionQueryParams GroundParams(Params);
		GroundParams.AddIgnoredActor(A);

		for (const float FY : GridFrac)
		{
			for (const float FX : GridFrac)
			{
				const float PX = Base.X + Ext.X * FX;
				const float PY = Base.Y + Ext.Y * FY;
				// Multi-step down-trace: the first hit is the roof, later hits are
				// lower terraces inside/below a shell (60-80 m towers). Accept the
				// first column point that lands inside the roof height band.
				float FromZ = TopZ;
				for (int32 Step = 0; Step < 4; ++Step)
				{
					FHitResult Hit;
					if (!World->LineTraceSingleByChannel(Hit,
						FVector(PX, PY, FromZ), FVector(PX, PY, BottomZ),
						ECC_WorldStatic, Params) || !Hit.bBlockingHit)
					{
						++NumNoHit;
						break;
					}
					// Ground under the hit: trace below it with the building ignored.
					float GroundZ = 0.0f;
					FHitResult Ground;
					bool bHaveGround = World->LineTraceSingleByChannel(Ground,
						FVector(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z - 100.0f),
						FVector(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z - 6000.0f),
						ECC_WorldStatic, GroundParams) && Ground.bBlockingHit;
					if (bHaveGround)
					{
						GroundZ = Ground.ImpactPoint.Z;
					}
					else
					{
						++NumNoGround;
					}
					const float Height = Hit.ImpactPoint.Z - GroundZ;
					const float StandZ = Hit.ImpactPoint.Z + RCThrowerCapsuleHalfHeight + RCThrowerRoofClearanceCm;
					if (Height < RoofMinHeightCm)
					{
						++NumTooLow; // already at ground level: no terrace this column
						break;
					}
					// Standing clearance: nobody inside a wall/parapet/roof slab.
					// (Overlap probe ignores the building itself: a roof terrace
					// point sits inside its own actor's bounds by definition, and
					// a hollow shell's AABB would otherwise reject every roof.)
					FCollisionQueryParams StandParams(Params);
					StandParams.AddIgnoredActor(A);
					const bool bBlocked = World->OverlapBlockingTestByChannel(
						FVector(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, StandZ), FQuat::Identity,
						ECC_WorldStatic, Capsule, StandParams);
					const float Penalty = Height > RoofMaxHeightCm
						? (Height - RoofMaxHeightCm)
						: (Height < RoofMinHeightCm ? (RoofMinHeightCm - Height) : 0.0f);
					FCandidate C;
					C.Loc = Hit.ImpactPoint;
					C.GroundZ = GroundZ;
					C.Score = FVector::Dist(Hit.ImpactPoint, PlayerLoc);
					C.Height = Height;
					C.Penalty = Penalty;
					if (Height > RoofMaxHeightCm)
					{
						++NumTooHigh;
						if (!bBlocked)
						{
							FallbackCandidates.Add(C); // e.g. a 60-80 m tower top
						}
						FromZ = Hit.ImpactPoint.Z - 80.0f; // look for a lower terrace
						continue;
					}
					if (bBlocked)
					{
						++NumBlocked;
						FromZ = Hit.ImpactPoint.Z - 80.0f; // try the next floor down
						continue;
					}
					// Good roof/terrace in the band: record it and stop this
					// column (the other columns keep probing this building).
					Candidates.Add(C);
					break;
				}
			}
		}
	}
	// Spread: nearest to the player first, then keep only spots at least
	// MinRoofGap apart so the roofs sit along the route instead of clustering.
	Candidates.Sort([](const FCandidate& L, const FCandidate& R) { return L.Score < R.Score; });
	auto AddSpot = [this](const FCandidate& C)
	{
		for (const FRCRoofSpot& Spot : RoofSpots)
		{
			if (FVector::Dist2D(Spot.Location, C.Loc) < RCThrowerMinRoofGapCm)
			{
				return false;
			}
		}
		FRCRoofSpot Spot;
		Spot.Location = C.Loc + FVector(0.0f, 0.0f, RCThrowerRoofClearanceCm);
		Spot.GroundZ = C.GroundZ;
		RoofSpots.Add(Spot);
		UE_LOG(LogRC, Log, TEXT("Thrower: roof spot %d at %s (height %.1f m, ground z %.0f)."),
			RoofSpots.Num() - 1, *C.Loc.ToCompactString(), C.Height / 100.0f, C.GroundZ);
		return true;
	};
	for (const FCandidate& C : Candidates)
	{
		if (RoofSpots.Num() >= MaxRoofSpots)
		{
			break;
		}
		AddSpot(C);
	}
	// Guarantee at least one spot even if nothing landed inside the band:
	// take the out-of-band candidates closest to the band (e.g. tower tops).
	if (RoofSpots.Num() == 0 && FallbackCandidates.Num() > 0)
	{
		FallbackCandidates.Sort([](const FCandidate& L, const FCandidate& R)
		{
			if (!FMath::IsNearlyEqual(L.Penalty, R.Penalty, 1.0f))
			{
				return L.Penalty < R.Penalty;
			}
			return L.Score < R.Score;
		});
		for (const FCandidate& C : FallbackCandidates)
		{
			if (RoofSpots.Num() >= FMath::Max(1, MaxRoofSpots / 2))
			{
				break;
			}
			AddSpot(C);
		}
		UE_LOG(LogRC, Warning, TEXT("Thrower: no roof in the %.0f-%.0f m band; using %d out-of-band fallback spot(s)."),
			RoofMinHeightCm / 100.0f, RoofMaxHeightCm / 100.0f, RoofSpots.Num());
	}
	// Absolute last resort: a solid point above the player, so a thrower always
	// exists (never a silent no-op run).
	if (RoofSpots.Num() == 0)
	{
		FHitResult Hit;
		FVector FallbackLoc = PlayerLoc + FVector(0.0f, 0.0f, 1200.0f);
		if (World->LineTraceSingleByChannel(Hit, FallbackLoc, PlayerLoc - FVector(0.0f, 0.0f, 200.0f),
			ECC_WorldStatic, Params) && Hit.bBlockingHit)
		{
			FallbackLoc = Hit.ImpactPoint + FVector(0.0f, 0.0f, RCThrowerCapsuleHalfHeight + RCThrowerRoofClearanceCm);
		}
		FRCRoofSpot Spot;
		Spot.Location = FallbackLoc;
		Spot.GroundZ = PlayerLoc.Z - 90.0f;
		RoofSpots.Add(Spot);
		UE_LOG(LogRC, Warning, TEXT("Thrower: no building roof found; last-resort spot at %s above the player."),
			*FallbackLoc.ToCompactString());
	}
	bRoofBandFound = Candidates.Num() > 0;
	bRoofsDiscovered = bRoofBandFound;
	UE_LOG(LogRC, Log,
		TEXT("Thrower: roof discovery found %d spot(s): buildings=%d candidates=%d fallbacks=%d rejected(noHit=%d tooLow=%d tooHigh=%d blocked=%d noGround=%d)."),
		RoofSpots.Num(), NumBuildings, Candidates.Num(), FallbackCandidates.Num(),
		NumNoHit, NumTooLow, NumTooHigh, NumBlocked, NumNoGround);
}

// ---- Thrower spawn / AI suppression ---------------------------------------
ARCThrowerZombie* URCThrowerSubsystem::SpawnThrowerActor(const FVector& Location)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARCThrowerZombie* Thrower = World->SpawnActor<ARCThrowerZombie>(
		ARCThrowerZombie::StaticClass(), Location, FRotator::ZeroRotator, Params);
	if (!Thrower)
	{
		return nullptr;
	}
	SuppressThrowerAI(Thrower);
	// Telemetry: a thrower is a real ARCZombieCharacter too (path=thrower), so a
	// roof-less fallback spot above the player shows up in the near-spawn log.
	URCZombieSpawner::LogSpawnProximity(World, TEXT("thrower"), Thrower->ZombieKind, Thrower->GetActorLocation());
	return Thrower;
}

void URCThrowerSubsystem::EnsureThrower(FRCRoofSpot& Spot, bool bRespawn)
{
	UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;
	ARCThrowerZombie* Existing = Spot.Thrower.Get();
	if (IsValid(Existing) && !Existing->IsDead())
	{
		return;
	}
	// Clear any previous thrower never-seen state on respawn.
	Spot.Thrower = nullptr;
	if (!World)
	{
		Spot.RespawnAtTime = Now + 1.0f;
		UE_LOG(LogRC, Warning, TEXT("Thrower: spawn failed at %s (no world); retry in 1.0 s."),
			*Spot.Location.ToCompactString());
		return;
	}
	ARCThrowerZombie* Thrower = SpawnThrowerActor(Spot.Location);
	if (!Thrower)
	{
		Spot.RespawnAtTime = Now + 1.0f;
		UE_LOG(LogRC, Warning, TEXT("Thrower: spawn FAILED at %s (SpawnActor returned null); retry in 1.0 s."),
			*Spot.Location.ToCompactString());
		return;
	}
	Spot.Thrower = Thrower;
	Spot.RespawnAtTime = -1.0f;
	Spot.NextThrowTime = Now + FMath::Max(0.5f, ThrowIntervalS);
	// Face the player on spawn so the thrower reads as a sentry.
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		FaceYaw(Thrower, Player->GetActorLocation() - Thrower->GetActorLocation());
	}
	UE_LOG(LogRC, Log, TEXT("Thrower: %s at %s (roof %s, hp %.0f, %.1f m above ground)."),
		bRespawn ? TEXT("respawned") : TEXT("spawned"),
		*Thrower->GetActorLocation().ToCompactString(), *Spot.Location.ToCompactString(),
		Thrower->Health, (Thrower->GetActorLocation().Z - Spot.GroundZ) / 100.0f);
}

void URCThrowerSubsystem::HandleThrowerDied(FRCRoofSpot& Spot)
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	Spot.RespawnAtTime = Now + FMath::Max(0.5f, RespawnDelayS);
	Spot.bSawPlayer = false;
	UE_LOG(LogRC, Log, TEXT("Thrower: died on roof %s; respawn in %.1f s."),
		*Spot.Location.ToCompactString(), RespawnDelayS);
}

// ---- Sight + throw loop ----------------------------------------------------
bool URCThrowerSubsystem::HasLineOfSight(ARCThrowerZombie* Thrower, const APawn* Player) const
{
	UWorld* World = GetWorld();
	if (!World || !Thrower || !Player || Player->IsHidden())
	{
		return false;
	}
	const FVector Start = Thrower->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
	const FVector End = Player->GetActorLocation();
	if (FVector::Dist(Start, End) > SightRangeCm)
	{
		return false;
	}
	FCollisionQueryParams Params(FName(TEXT("RCThrowerSight")), false, Thrower);
	Params.AddIgnoredActor(Player);
	FHitResult Hit;
	const bool bBlocked = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	return !bBlocked;
}

void URCThrowerSubsystem::TickThrowers(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || RoofSpots.Num() == 0)
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	const ARCPlayerCharacter* PlayerChar = Cast<ARCPlayerCharacter>(Player);
	const bool bPlayerAlive = Player != nullptr && (PlayerChar == nullptr || !PlayerChar->IsDead());
	for (FRCRoofSpot& Spot : RoofSpots)
	{
		// ---- First spawn or respawn ----
		// RespawnAtTime semantics: < 0 = no pending respawn (a never-spawned
		// spot starts here too, which is what the first live run was missing),
		// >= 0 = earliest time the next thrower may appear.
		ARCThrowerZombie* Thrower = Spot.Thrower.Get();
		const bool bDead = IsValid(Thrower) && Thrower->IsDead();
		if (!IsValid(Thrower) || bDead)
		{
			if (bDead && Spot.RespawnAtTime < 0.0f)
			{
				HandleThrowerDied(Spot);
			}
			if (Spot.RespawnAtTime < 0.0f || Now >= Spot.RespawnAtTime)
			{
				// Make sure the corpse is cleared before the next one spawns.
				if (IsValid(Thrower))
				{
					Thrower->Destroy();
				}
				EnsureThrower(Spot, bDead);
			}
			continue;
		}
		if (!bThrowersEnabled || !bPlayerAlive)
		{
			Spot.bSawPlayer = false;
			continue;
		}
		// ---- Sight poll (LOS + 90 m) ----
		Spot.bSawPlayer = HasLineOfSight(Thrower, Player);
		if (!Spot.bSawPlayer)
		{
			continue;
		}
		// Face the player while it can see them (wind-up reads on the skyline).
		FaceYaw(Thrower, Player->GetActorLocation() - Thrower->GetActorLocation());
		// ---- 5 s throw cycle ----
		if (Now < Spot.NextThrowTime)
		{
			continue;
		}
		Spot.NextThrowTime = Now + FMath::Max(0.5f, ThrowIntervalS);
		StartThrow(Spot, Player->GetActorLocation(), Now);
	}
}

void URCThrowerSubsystem::StartThrow(FRCRoofSpot& Spot, const FVector& TargetLocation, float Now)
{
	ARCThrowerZombie* Thrower = Spot.Thrower.Get();
	if (!Thrower || Thrower->IsDead())
	{
		return;
	}
	// Stack cap: never grow the horde without bound.
	const int32 Alive = CountAliveZombies();
	if (Alive > MaxAliveZombies)
	{
		UE_LOG(LogRC, Log, TEXT("Thrower: skipped throw (%d zombies alive > %d cap)."), Alive, MaxAliveZombies);
		return;
	}
	// Wind-up animation: reuse the generic attack wind-up (or procedural pose
	// handled in visuals) aimed at the throw point at the player.
	FaceYaw(Thrower, TargetLocation - Thrower->GetActorLocation());
	AActor* AimActor = EnsureThrowTarget();
	Thrower->TryStartAttack(AimActor);
	UE_LOG(LogRC, Log, TEXT("Thrower: throw wind-up at %s (target %s), %d zombies."),
		*Thrower->GetActorLocation().ToCompactString(), *TargetLocation.ToCompactString(), ZombiesPerThrow);
	(void)Now;
	// Fire on a short timer after the wind-up so the fling follows the pose.
	PendingFireThrower = Thrower;
	PendingFireTarget = TargetLocation;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(PendingFireTimer, this,
			&URCThrowerSubsystem::FireThrownZombiesNow, FMath::Max(0.05f, ThrowWindupS), false);
	}
}

void URCThrowerSubsystem::FireThrownZombiesNow()
{
	FireThrownZombies(PendingFireThrower.Get(), PendingFireTarget);
	PendingFireThrower = nullptr;
	PendingFireTarget = FVector::ZeroVector;
}

AActor* URCThrowerSubsystem::EnsureThrowTarget()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	if (!IsValid(ThrowTarget))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ThrowTarget = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector,
			FRotator::ZeroRotator, Params);
		if (ThrowTarget)
		{
			ThrowTarget->SetActorEnableCollision(false);
			ThrowTarget->SetActorHiddenInGame(true);
		}
	}
	if (ThrowTarget)
	{
		ThrowTarget->SetActorLocation(GetPlayerLocationForThrow());
	}
	return ThrowTarget;
}

FVector URCThrowerSubsystem::GetPlayerLocationForThrow() const
{
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		return Player->GetActorLocation();
	}
	return FVector::ZeroVector;
}

// ---- Throwing: ballistic arcs that land as normal chasing zombies ---------
bool URCThrowerSubsystem::FindLandingSpot(const FVector& Desired, const FVector& Start, FVector& OutGround) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// Try the desired point, then a ring of nearby offsets: the landing point
	// must be solid ground, inside the city, on/near the player's storey and
	// accepted by the shared zombie spawn validator (navmesh + no wall overlap).
	//
	// HARD PLAYER FLOOR: the throw is aimed AT the player (Desired is the player
	// position plus <=110 cm of spread), so the raw landing point sits in melee
	// range and read as "a zombie spawned right into me". Every candidate is
	// therefore rejected when it is closer than RCThrowMinPlayerDistCm to the
	// player, and the wider outer ring below supplies the fallback spots the
	// throw arcs into instead (still clearly thrown at you, but never on you).
	const FVector Offsets[] = {
		FVector::ZeroVector,
		FVector(120.0f, 0.0f, 0.0f), FVector(-120.0f, 0.0f, 0.0f),
		FVector(0.0f, 120.0f, 0.0f), FVector(0.0f, -120.0f, 0.0f),
		FVector(180.0f, 180.0f, 0.0f), FVector(-180.0f, 180.0f, 0.0f),
		FVector(180.0f, -180.0f, 0.0f), FVector(-180.0f, -180.0f, 0.0f),
		// Inner ring (~14 m): kept for the case where the player has walked a
		// long way from the throw's Desired point, so these can still clear
		// the 30 m floor without reaching for a far offset.
		FVector(1300.0f, 0.0f, 0.0f), FVector(-1300.0f, 0.0f, 0.0f),
		FVector(0.0f, 1300.0f, 0.0f), FVector(0.0f, -1300.0f, 0.0f),
		FVector(1000.0f, 1000.0f, 0.0f), FVector(-1000.0f, 1000.0f, 0.0f),
		FVector(1000.0f, -1000.0f, 0.0f), FVector(-1000.0f, -1000.0f, 0.0f),
		// 30 m ring (axes 3000 cm, diagonals 2200 cm ~= 3111 cm): the first
		// ring that can satisfy the 30 m floor, so a floored throw lands on
		// the ground the body was aimed at, just at ring distance.
		FVector(3000.0f, 0.0f, 0.0f), FVector(-3000.0f, 0.0f, 0.0f),
		FVector(0.0f, 3000.0f, 0.0f), FVector(0.0f, -3000.0f, 0.0f),
		FVector(2200.0f, 2200.0f, 0.0f), FVector(-2200.0f, 2200.0f, 0.0f),
		FVector(2200.0f, -2200.0f, 0.0f), FVector(-2200.0f, -2200.0f, 0.0f),
		// 40 m ring (axes 3800 cm, diagonals 2800 cm ~= 3960 cm): last resort
		// when the 30 m ring is all wall / void / off-storey, so the throw is
		// dropped only when there is truly nowhere safe to land.
		FVector(3800.0f, 0.0f, 0.0f), FVector(-3800.0f, 0.0f, 0.0f),
		FVector(0.0f, 3800.0f, 0.0f), FVector(0.0f, -3800.0f, 0.0f),
		FVector(2800.0f, 2800.0f, 0.0f), FVector(-2800.0f, 2800.0f, 0.0f),
		FVector(2800.0f, -2800.0f, 0.0f), FVector(-2800.0f, -2800.0f, 0.0f)
	};
	const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	const FVector PlayerLoc = Player ? Player->GetActorLocation() : FVector::ZeroVector;
	FCollisionQueryParams Params(FName(TEXT("RCThrowerLand")), false);
	for (const FVector& Offset : Offsets)
	{
		const FVector Probe = Desired + Offset;
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit,
			FVector(Probe.X, Probe.Y, Probe.Z + 300.0f),
			FVector(Probe.X, Probe.Y, Probe.Z - 900.0f),
			ECC_WorldStatic, Params) || !Hit.bBlockingHit)
		{
			continue;
		}
		const FVector Ground = Hit.ImpactPoint;
		if (Ground.Z < RCThrowLandMinZ)
		{
			continue; // fell into the void / off the map
		}
		// Storey tolerance widens with the offset distance: a 30-40 m fallback
		// landing legitimately sits a few metres higher/lower (slope, kerb, low
		// wall) while a different STOREY is still rejected.
		const float StoreyToleranceCm = 450.0f + Offset.Size2D() * 0.35f;
		if (FMath::Abs(Ground.Z - Desired.Z) > StoreyToleranceCm)
		{
			continue; // a different storey (roof / basement), not a sane landing
		}
		FVector Validated;
		if (!ARCZombieCharacter::ValidateSpawnLocation(World, Ground + FVector(0.0f, 0.0f, 90.0f),
			EZombieKind::Walker, Validated, FString()))
		{
			continue;
		}
		// Same hard floor as every other spawn path, applied to the FINAL point
		// (the validator nudges): a thrown zombie must land clear of the player.
		if (Player && FVector::Dist2D(Validated, PlayerLoc) < RCThrowMinPlayerDistCm)
		{
			continue; // Landed on top of the player: try the next (outer) spot.
		}
		// ---- ROOFTOP GATE: a thrown zombie must LAND AT STREET LEVEL ----
		// The storey tolerance above widens with the offset distance, so a
		// 30-40 m ring spot could land on a low rooftop; and the validator's
		// navmesh nudge can pull the landing point onto a disconnected roof
		// island inside the 8 m navmesh volume. Both strand the zombie, so the
		// FINAL validated landing point must be street level (thrower PAWNS
		// stay on their roofs: only the landing spot is gated here).
		{
			FString RoofWhy;
			if (!URCZombieSpawner::IsAtGroundLevel(World, Validated, &RoofWhy))
			{
				URCZombieSpawner::LogGroundReject(World, TEXT("throw"), Validated, RoofWhy);
				continue; // Roof / other storey: try the next (outer) spot.
			}
		}
		OutGround = Validated - FVector(0.0f, 0.0f, 90.0f);
		return true;
	}
	return false;
}

void URCThrowerSubsystem::FireThrownZombies(ARCThrowerZombie* Thrower, const FVector& TargetLocation)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(Thrower) || Thrower->IsDead())
	{
		return;
	}
	const FVector Origin = GetThrowOrigin(Thrower);
	const int32 Count = FMath::Max(1, ZombiesPerThrow);
	int32 Fired = 0;
	for (int32 I = 0; I < Count; ++I)
	{
		// Aim small spread around the player (side/forward offset).
		const FVector ToTarget = TargetLocation - Origin;
		const FVector Flat = FVector(ToTarget.X, ToTarget.Y, 0.0f).GetSafeNormal();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Flat);
		const float Angle = (Count > 1) ? ((float)I / (float)(Count - 1) - 0.5f) * 2.0f : 0.0f;
		const FVector Spread = Side * (Angle * RCThrowSpreadSideCm)
			+ Flat * FMath::FRandRange(-RCThrowAimSpreadCm * 0.3f, RCThrowAimSpreadCm);
		const FVector Desired = TargetLocation + Spread;
		FVector Ground;
		if (!FindLandingSpot(Desired, Origin, Ground))
		{
			continue; // no safe landing: skip this one (never inside walls)
		}
		// Spawn the zombie hidden at the thrower, then fly its capsule along the
		// arc; on landing it becomes a normal chasing zombie.
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARCZombieCharacter* Z = World->SpawnActor<ARCZombieCharacter>(
			ARCZombieCharacter::StaticClass(), Origin, FRotator::ZeroRotator, Params);
		if (!Z)
		{
			continue;
		}
		Z->SetKind(EZombieKind::Walker);
		Z->SetActorHiddenInGame(true);
		Z->SetActorEnableCollision(false);
		Z->SetActorTickEnabled(false);
		if (AController* C = Z->GetController())
		{
			C->SetActorTickEnabled(false);
		}
		FRCThrownZombie Flight;
		Flight.Zombie = Z;
		Flight.Start = Origin;
		Flight.Target = Ground + FVector(0.0f, 0.0f, 90.0f);
		const float Dist = FVector::Dist(Flight.Start, Flight.Target);
		Flight.Duration = FMath::Clamp(Dist / 1500.0f, 0.45f, 1.6f);
		Flight.StartGroundZ = Origin.Z;
		Flight.TargetGroundZ = Ground.Z;
		Flight.SpinRate = FRotator(FMath::FRandRange(-540.0f, 540.0f),
			FMath::FRandRange(-180.0f, 180.0f), FMath::FRandRange(-420.0f, 420.0f));
		Flight.Elapsed = -(float)I * ThrowStaggerS;
		Flights.Add(Flight);
		++Fired;
	}
	UE_LOG(LogRC, Log, TEXT("Thrower: threw %d/%d zombie(s) from %s toward %s."),
		Fired, Count, *Origin.ToCompactString(), *TargetLocation.ToCompactString());
}

void URCThrowerSubsystem::TickFlights(float DeltaSeconds)
{
	for (int32 I = Flights.Num() - 1; I >= 0; --I)
	{
		FRCThrownZombie& F = Flights[I];
		ARCZombieCharacter* Z = F.Zombie.Get();
		if (!IsValid(Z) || Z->IsDead())
		{
			Flights.RemoveAt(I);
			continue;
		}
		F.Elapsed += DeltaSeconds;
		if (F.Elapsed < 0.0f)
		{
			continue; // staggered start
		}
		const float Alpha = FMath::Clamp(F.Elapsed / FMath::Max(0.05f, F.Duration), 0.0f, 1.0f);
		// Ballistic arc: straight line in XY plus a parabola in Z.
		FVector Pos = FMath::Lerp(F.Start, F.Target, Alpha);
		const float ArcHeight = FMath::Max(120.0f, FMath::Abs(F.Target.Z - F.Start.Z) * 0.35f);
		Pos.Z += FMath::Sin(Alpha * PI) * ArcHeight;
		Z->SetActorLocation(Pos, false, nullptr, ETeleportType::TeleportPhysics);
		// Tumbling: spin the visual while in the air.
		Z->SetActorRotation(FRotator(Alpha * F.SpinRate.Pitch, Alpha * F.SpinRate.Yaw, Alpha * F.SpinRate.Roll));
		if (Alpha >= 1.0f)
		{
			LandZombie(F);
		}
	}
}

void URCThrowerSubsystem::LandZombie(FRCThrownZombie& Flight)
{
	ARCZombieCharacter* Z = Flight.Zombie.Get();
	if (!Z)
	{
		Flight.bLanded = true;
		return;
	}
	// The player may have walked INTO the landing zone during the flight, so the
	// hard player floor is re-checked at the landing INSTANT (the body is still
	// hidden here): re-aim the arc to a legal spot, or drop the throw.
	if (const UWorld* LandWorld = GetWorld())
	{
		if (const APawn* LandPlayer = UGameplayStatics::GetPlayerPawn(LandWorld, 0))
		{
			const float LiveDistCm = FVector::Dist2D(Flight.Target, LandPlayer->GetActorLocation());
			if (LiveDistCm < RCThrowMinPlayerDistCm)
			{
				FVector NewGround;
				if (FindLandingSpot(LandPlayer->GetActorLocation(), Flight.Start, NewGround))
				{
					Flight.Start = Z->GetActorLocation();
					Flight.Target = NewGround + FVector(0.0f, 0.0f, 90.0f);
					Flight.TargetGroundZ = NewGround.Z;
					Flight.Elapsed = 0.0f;
					Flight.Duration = FMath::Clamp(
						FVector::Dist(Flight.Start, Flight.Target) / 1500.0f, 0.45f, 1.6f);
					UE_LOG(LogRC, Log,
						TEXT("Thrower: landing point %.1f m from the player at touch-down; re-aiming the arc to %.1f m."),
						LiveDistCm / 100.0f,
						FVector::Dist2D(Flight.Target, LandPlayer->GetActorLocation()) / 100.0f);
					return;
				}
				// Nowhere safe at all: abort the throw while the body is hidden.
				UE_LOG(LogRC, Warning,
					TEXT("Thrower: landing point %.1f m from the player at touch-down and no safe retarget; throw dropped."),
					LiveDistCm / 100.0f);
				Flight.bLanded = true;
				const int32 AbortIndex = Flights.IndexOfByPredicate(
					[&](const FRCThrownZombie& F) { return F.bLanded || F.Zombie.Get() == Z; });
				if (AbortIndex != INDEX_NONE)
				{
					Flights.RemoveAt(AbortIndex);
				}
				Z->Destroy();
				return;
			}
		}
	}
	// Snap upright on the validated ground point, show it, and hand it to the
	// normal zombie AI so it chases the player from here.
	Z->SetActorLocation(Flight.Target, false, nullptr, ETeleportType::TeleportPhysics);
	Z->SetActorRotation(FRotator::ZeroRotator);
	Z->SetActorHiddenInGame(false);
	Z->SetActorEnableCollision(true);
	Z->SetActorTickEnabled(true);
	// The zombie AI may have been suppressed on spawn (hidden/tick); re-arm it.
	if (AController* C = Z->GetController())
	{
		C->SetActorTickEnabled(true);
	}
	else if (Z->AIControllerClass != nullptr)
	{
		Z->SpawnDefaultController();
	}
	Flight.bLanded = true;
	const int32 Index = Flights.IndexOfByPredicate([&](const FRCThrownZombie& F) { return F.bLanded || F.Zombie.Get() == Z; });
	if (Index != INDEX_NONE)
	{
		Flights.RemoveAt(Index);
	}
	URCZombieSpawner::LogSpawnProximity(GetWorld(), TEXT("throw"), Z->ZombieKind, Z->GetActorLocation());
	UE_LOG(LogRC, Log, TEXT("Thrower: zombie landed at %s and resumed chasing."), *Flight.Target.ToCompactString());
}

TArray<FVector> URCThrowerSubsystem::GetRoofSpotLocations() const
{
	TArray<FVector> Out;
	for (const FRCRoofSpot& Spot : RoofSpots)
	{
		Out.Add(Spot.Location);
	}
	return Out;
}

void URCThrowerSubsystem::SuppressThrowerAI(ARCThrowerZombie* Thrower) const
{
	if (!Thrower)
	{
		return;
	}
	// Kill the brain first: ARCZombieCharacter auto-possesses on spawn.
	if (AController* C = Thrower->GetController())
	{
		C->UnPossess();
		C->SetActorTickEnabled(false);
		C->Destroy();
	}
	if (UCharacterMovementComponent* Move = Thrower->GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->DisableMovement();
		Move->SetComponentTickEnabled(false);
	}
	// Bigger than a normal zombie (visibly the rooftop thrower).
	Thrower->SetActorScale3D(FVector(ThrowerScale));
	// More HP than a walker but still dies to a few rifle hits.
	Thrower->SetKind(EZombieKind::Brute);
	Thrower->MaxHealth = Thrower->GetKindMaxHealth(EZombieKind::Brute) * ThrowerHealthScale;
	Thrower->Health = Thrower->MaxHealth;
	// Keep the actor ticking only for corpse collapse; fence it in so a shot
	// cannot slide it off the roof (the capsule never moves again).
	Thrower->SetActorTickEnabled(true);
	// Never auto-groan on the roof, and no AI tick.
	if (UCharacterMovementComponent* Move = Thrower->GetCharacterMovement())
	{
		Move->bRunPhysicsWithNoController = false;
		Move->bOrientRotationToMovement = false;
	}
}
