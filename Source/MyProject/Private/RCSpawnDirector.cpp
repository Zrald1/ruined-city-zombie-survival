// Ruined City -- spawn director implementation (Stage 3, solo-authored).
#include "RCSpawnDirector.h"

#include "RC.h"
#include "RCCompanionAIController.h"
#include "RCCompanionCharacter.h"
#include "RCPlayerCharacter.h"
#include "RCZombieCharacter.h"
#include "RCProceduralAudio.h"
#include "RCZombieSpawner.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

ARCSpawnDirector::ARCSpawnDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	CompanionClass = ARCPlayerCharacter::StaticClass();
	ZombieClass = ARCZombieCharacter::StaticClass();
}

void ARCSpawnDirector::BeginPlay()
{
	Super::BeginPlay();
	SpawnSquad();
	// First bind sweep runs on the first tick (after the S2 spawner populates).
	BindTimer = 0.0f;
}

void ARCSpawnDirector::SpawnSquad()
{
	// Solo-survivor mode: the run is intentionally player-only. Keep the
	// director alive for zombie binding/waves, but do not create the four
	// AI player-clone companions.
	SquadClones.Reset();
	UE_LOG(LogRC, Log, TEXT("RCSpawnDirector: solo mode; companion squad disabled."));
}

void ARCSpawnDirector::SweepBindings()
{
	// Bind every zombie exactly once (horde + wave + late reinforcements).
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsOfClass(this, ARCZombieCharacter::StaticClass(), Found);
	for (AActor* A : Found)
	{
		ARCZombieCharacter* Z = Cast<ARCZombieCharacter>(A);
		if (Z == nullptr || BoundZombies.Contains(Z))
		{
			continue;
		}
		Z->OnZombieDied.AddDynamic(this, &ARCSpawnDirector::HandleZombieDied);
		Z->OnZombieSound.AddDynamic(this, &ARCSpawnDirector::HandleZombieSound);
		BoundZombies.Add(Z);
	}
	// Prune stale bindings (destroyed zombies) so the sets never grow stale.
	TArray<TWeakObjectPtr<ARCZombieCharacter>> Stale;
	for (const TWeakObjectPtr<ARCZombieCharacter>& W : BoundZombies)
	{
		if (!W.IsValid())
		{
			Stale.Add(W);
		}
	}
	for (const TWeakObjectPtr<ARCZombieCharacter>& W : Stale)
	{
		BoundZombies.Remove(W);
		HordeMap.Remove(W);
	}

	// Rebuild zombie -> horde attribution from the S2 spawner (cheap at this scale).
	HordeMap.Reset();
	if (URCZombieSpawner* Spawner = URCZombieSpawner::Get(GetWorld()))
	{
		for (const FRCHordeSpawnRow& Row : Spawner->GetHordeRows())
		{
			for (ACharacter* Z : Spawner->GetZombiesForHorde(Row.HordeId))
			{
				if (ARCZombieCharacter* ZC = Cast<ARCZombieCharacter>(Z))
				{
					HordeMap.Add(ZC, Row.HordeId);
				}
			}
		}
	}
	for (const TWeakObjectPtr<ARCZombieCharacter>& W : WaveZombies)
	{
		if (W.IsValid())
		{
			HordeMap.Add(W, FName(TEXT("DEFENSE")));
		}
	}
}

void ARCSpawnDirector::TriggerDefenseWave(FVector Location, int32 Total, float IntervalS)
{
	WaveLocation = Location;
	WaveRemaining = FMath::Max(0, Total);
	WaveInterval = FMath::Max(0.5f, IntervalS);
	WaveTimer = 0.0f; // First wave zombie spawns immediately.
	UE_LOG(LogRC, Log, TEXT("RCSpawnDirector: defense wave x%d at %s."), WaveRemaining, *Location.ToString());
}

void ARCSpawnDirector::TickDefenseWave(float DeltaTime)
{
	if (WaveRemaining <= 0)
	{
		return;
	}
	WaveTimer -= DeltaTime;
	if (WaveTimer > 0.0f)
	{
		return;
	}
	WaveTimer = WaveInterval;
	SpawnWaveZombie();
	--WaveRemaining;
}

void ARCSpawnDirector::SpawnWaveZombie()
{
	UWorld* World = GetWorld();
	if (ZombieClass == nullptr || World == nullptr)
	{
		return;
	}
	// Ring candidates around the defense point, each validated through the
	// shared helper (nav projection with the sane-delta rule + WorldStatic
	// capsule overlap). A point on the 1.5-2.5 m ring can easily be inside a
	// wall, so retry a few angles/radii before skipping.
	const EZombieKind Kind = EZombieKind::Walker;
	FVector Validated = FVector::ZeroVector;
	bool bHaveLocation = false;
	const float ApproachYawDeg = FMath::FRand() * 360.0f;
	// WaveLocation is caller-supplied (defend_bridge normally passes the bridge
	// point, but nothing stops a caller passing the player's own position), so
	// the same hard player floor as the horde ring is enforced here: a defense
	// wave may never drop a body within 15 m of the player pawn.
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0);
	const FVector PlayerLoc = PlayerPawn ? PlayerPawn->GetActorLocation() : FVector::ZeroVector;
	const float HardMinPlayerDistCm = 1500.0f;
	// Per-call roof-reject tally (reported in the skip warning and, when a
	// point IS found, in the success log below).
	int32 RoofRejects = 0;
	for (int32 Attempt = 0; Attempt < 8 && !bHaveLocation; ++Attempt)
	{
		const float AngleDeg = ApproachYawDeg + Attempt * 45.0f;
		const float RadiusCm = (Attempt < 4)
			? FMath::FRandRange(1500.0f, 2500.0f)
			: FMath::FRandRange(600.0f, 3200.0f);
		const FVector Offset = FRotator(0.0f, AngleDeg, 0.0f).Vector() * RadiusCm;
		const FVector Candidate = WaveLocation + Offset + FVector(0.0f, 0.0f, 200.0f);
		if (!ARCZombieCharacter::ValidateSpawnLocation(World, Candidate, Kind, Validated,
			FString(TEXT("wave"))))
		{
			continue;
		}
		// Floor on the FINAL validated point (the validator can nudge it).
		if (PlayerPawn && FVector::Dist2D(Validated, PlayerLoc) < HardMinPlayerDistCm)
		{
			continue; // Closer than the player floor for the player's position.
		}
		// ---- ROOFTOP GATE (final validated point, after the navmesh nudge) ----
		// Same hole as the horde wave: ProjectPointToNavigation snaps to the
		// CLOSEST polygon regardless of connectivity, and the 8 m navmesh
		// volume covers low rooftops, so a ground candidate near a building can
		// be nudged up onto a disconnected roof island. Only street level is a
		// legal defense-wave spawn.
		{
			FString RoofWhy;
			if (!URCZombieSpawner::IsAtGroundLevel(World, Validated, &RoofWhy))
			{
				++RoofRejects;
				URCZombieSpawner::LogGroundReject(World, TEXT("defense"), Validated, RoofWhy);
				continue;
			}
		}
		bHaveLocation = true;
		break;
	}
	if (!bHaveLocation)
	{
		UE_LOG(LogRC, Warning,
			TEXT("RCSpawnDirector: no validated spawn point for defense wave at %s (roof_rejects=%d); zombie skipped."),
			*WaveLocation.ToString(), RoofRejects);
		return;
	}
	const FTransform SpawnTm(FRotator(0.0f, ApproachYawDeg + 180.0f, 0.0f), Validated);
	ARCZombieCharacter* Z = World->SpawnActorDeferred<ARCZombieCharacter>(
		ZombieClass, SpawnTm, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (Z == nullptr)
	{
		return;
	}
	UGameplayStatics::FinishSpawningActor(Z, SpawnTm);
	WaveZombies.Add(Z);
	++DefenseAlive;
	if (RoofRejects > 0)
	{
		UE_LOG(LogRC, Log,
			TEXT("RCSpawnDirector: defense wave roof_rejects=%d (candidates cut off a rooftop) before a street-level spawn."),
			RoofRejects);
	}
	// Near-spawn telemetry (same helper/log line as every other spawn path).
	URCZombieSpawner::LogSpawnProximity(World, TEXT("defense"), Kind, Z->GetActorLocation());
}

void ARCSpawnDirector::HandleZombieDied(ARCZombieCharacter* Zombie, AController* Killer, AActor* DamageCauser)
{
	(void)Killer;
	(void)DamageCauser;
	if (Zombie == nullptr)
	{
		return;
	}
	// S2 contract: this broadcast fires pre-ragdoll, so the location is valid.
	const FVector DeathLocation = Zombie->GetActorLocation();
	const FName HordeId = HordeMap.FindRef(Zombie);
	if (HordeId == FName(TEXT("DEFENSE")))
	{
		DefenseAlive = FMath::Max(0, DefenseAlive - 1);
	}
	OnZombieDied.Broadcast(Zombie, HordeId, DeathLocation);
}

void ARCSpawnDirector::HandleZombieSound(EZombieSoundKind SoundKind)
{
	// DEFERRED (user call, post-gameplay pass): zombie vocals need the source
	// actor for positional audio, but the S2 broadcast carries Kind only.
	// Bind stays (no-op); the voice/sound pass extends the delegate then.
	(void)SoundKind;
}

static bool RCSquadPawnDead(const APawn* P)
{
	if (const ARCCompanionCharacter* C = Cast<ARCCompanionCharacter>(P))
	{
		return C->IsDead();
	}
	if (const ARCPlayerCharacter* C = Cast<ARCPlayerCharacter>(P))
	{
		return C->IsDead();
	}
	return true;
}

void ARCSpawnDirector::RequestSquadRegroup()
{
	for (const TWeakObjectPtr<APawn>& W : SquadClones)
	{
		APawn* C = W.Get();
		if (C == nullptr || RCSquadPawnDead(C))
		{
			continue;
		}
		if (ARCompanionAIController* Brain = Cast<ARCompanionAIController>(C->GetController()))
		{
			Brain->RequestRegroup();
		}
	}
}

int32 ARCSpawnDirector::GetLivingSquadCount() const
{
	int32 Alive = 0;
	for (const TWeakObjectPtr<APawn>& W : SquadClones)
	{
		if (const APawn* C = W.Get())
		{
			if (!RCSquadPawnDead(C))
			{
				++Alive;
			}
		}
	}
	return Alive;
}

void ARCSpawnDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	BindTimer -= DeltaTime;
	if (BindTimer <= 0.0f)
	{
		BindTimer = BindSweepInterval;
		SweepBindings();
	}
	TickDefenseWave(DeltaTime);
}
