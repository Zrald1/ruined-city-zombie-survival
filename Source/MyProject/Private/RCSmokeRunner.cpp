// Ruined City -- smoke runner implementation (Stage 5, solo-authored).
#include "RCSmokeRunner.h"

#include "HAL/PlatformMisc.h"
#include "RC.h"
#include "RCCoachDirector.h"
#include "RCCompanionCharacter.h"
#include "RCNoiseSubsystem.h"
#include "RCNoiseTypes.h"
#include "RCObjectiveManager.h"
#include "RCPlayerCharacter.h"
#include "RCSaveSubsystem.h"
#include "RCSpawnDirector.h"
#include "RCTrapBase.h"
#include "RCZombieCharacter.h"
#include "RCZombieAIController.h"
#include "RCZombieSpawner.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

ARCSmokeRunner::ARCSmokeRunner()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARCSmokeRunner::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* Mgr = UGameplayStatics::GetActorOfClass(this, ARCObjectiveManager::StaticClass()))
	{
		Cast<ARCObjectiveManager>(Mgr)->OnChainFinished.AddDynamic(this, &ARCSmokeRunner::HandleChainFinished);
	}
	UE_LOG(LogRC, Log, TEXT("SMOKE begin"));
	EnterPhase(0);
}

void ARCSmokeRunner::Check(bool bCond, const FString& Name)
{
	++CheckCount;
	if (bCond)
	{
		UE_LOG(LogRC, Log, TEXT("SMOKE PASS %s"), *Name);
	}
	else
	{
		++FailCount;
		UE_LOG(LogRC, Error, TEXT("SMOKE FAIL %s"), *Name);
	}
}

void ARCSmokeRunner::EnterPhase(int32 NewPhase)
{
	Phase = NewPhase;
	PhaseTick = 0;
	UE_LOG(LogRC, Log, TEXT("SMOKE phase %d"), Phase);
}

ARCPlayerCharacter* ARCSmokeRunner::GetPlayer() const
{
	return Cast<ARCPlayerCharacter>(UGameplayStatics::GetPlayerPawn(const_cast<ARCSmokeRunner*>(this), 0));
}

void ARCSmokeRunner::TeleportPlayer(const FVector& WorldLoc)
{
	if (ARCPlayerCharacter* P = GetPlayer())
	{
		P->SetActorLocation(WorldLoc + FVector(0.0f, 0.0f, 300.0f), false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void ARCSmokeRunner::HandleChainFinished(FName ObjectiveId)
{
	(void)ObjectiveId;
	bChainFinished = true;
}

void ARCSmokeRunner::Finish()
{
	UE_LOG(LogRC, Log, TEXT("SMOKE RESULT %s (%d/%d checks)"),
		FailCount == 0 ? TEXT("PASS") : TEXT("FAIL"), CheckCount - FailCount, CheckCount);
	FPlatformMisc::RequestExit(false);
}

void ARCSmokeRunner::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	++PhaseTick;

	ARCObjectiveManager* Mgr = nullptr;
	if (AActor* A = UGameplayStatics::GetActorOfClass(this, ARCObjectiveManager::StaticClass()))
	{
		Mgr = Cast<ARCObjectiveManager>(A);
	}

	switch (Phase)
	{
	case 0: // Boot state.
		if (PhaseTick == 5)
		{
			Check(GetPlayer() != nullptr, TEXT("P0 player exists"));
			TArray<AActor*> Squad;
			UGameplayStatics::GetAllActorsOfClass(this, ARCCompanionCharacter::StaticClass(), Squad);
			Check(Squad.Num() == 0, FString::Printf(TEXT("P0 solo squad==0 (got %d)"), Squad.Num()));
			URCZombieSpawner* Spawner = URCZombieSpawner::Get(GetWorld());
			Check(Spawner != nullptr && Spawner->GetAliveCount() > 0, TEXT("P0 hordes populated"));
			Check(Mgr != nullptr, TEXT("P0 objective manager exists"));
			if (Mgr != nullptr)
			{
				FRCObjectiveRow Row;
				Check(Mgr->GetActiveRow(Row), TEXT("P0 chain non-empty"));
				Check(Mgr->GetActiveObjectiveId() == FName(TEXT("reach_plaza")), TEXT("P0 active==reach_plaza"));
			}
			TArray<AActor*> Traps;
			UGameplayStatics::GetAllActorsOfClass(this, ARCTrapBase::StaticClass(), Traps);
			Check(Traps.Num() == 7, FString::Printf(TEXT("P0 traps==7 (got %d)"), Traps.Num()));
			if (AActor* Coach = UGameplayStatics::GetActorOfClass(this, ARCCoachDirector::StaticClass()))
			{
				Check(Cast<ARCCoachDirector>(Coach)->GetHintCount() > 0, TEXT("P0 coach rows loaded"));
			}
			else
			{
				Check(false, TEXT("P0 coach director exists"));
			}
			if (URCSaveSubsystem* Saves = GetWorld()->GetSubsystem<URCSaveSubsystem>())
			{
				Check(Saves->HasCheckpoint(), TEXT("P0 START checkpoint saved"));
			}
			EnterPhase(1);
		}
		break;

	case 1: // Plaza reach -> clear_tomb.
		if (PhaseTick == 1)
		{
			TeleportPlayer(ARCObjectiveManager::LayoutMetersToWorld(180.0f, 173.0f));
		}
		if (PhaseTick == 45)
		{
			UE_LOG(LogRC, Log, TEXT("SMOKE DBG P1 active=%s mgr=%p"),
				Mgr != nullptr ? *Mgr->GetActiveObjectiveId().ToString() : TEXT("NULL"), Mgr);
			Check(Mgr != nullptr && Mgr->GetActiveObjectiveId() == FName(TEXT("clear_tomb")), TEXT("P1 reach->clear_tomb"));
			EnterPhase(2);
		}
		break;

	case 2: // Tomb kill-credit -> vault_ring.
		if (PhaseTick == 1)
		{
			if (URCZombieSpawner* Spawner = URCZombieSpawner::Get(GetWorld()))
			{
				FDamageEvent Evt;
				int32 Found = 0;
				for (ACharacter* Z : Spawner->GetZombiesForHorde(FName(TEXT("HORDE_PLAZA"))))
				{
					if (IsValid(Z))
					{
						++Found;
						Z->TakeDamage(999.0f, Evt, nullptr, GetPlayer());
					}
				}
				UE_LOG(LogRC, Log, TEXT("SMOKE DBG P2 attacked %d HORDE_PLAZA"), Found);
			}
		}
		if (PhaseTick == 45)
		{
			if (URCZombieSpawner* SpawnerDbg = URCZombieSpawner::Get(GetWorld()))
			{
				UE_LOG(LogRC, Log, TEXT("SMOKE DBG P2 alive=%d killed=%d"),
					SpawnerDbg->GetAliveCount(), SpawnerDbg->GetTotalKilled());
			}
			UE_LOG(LogRC, Log, TEXT("SMOKE DBG P2 active=%s progress=%.2f"),
				Mgr != nullptr ? *Mgr->GetActiveObjectiveId().ToString() : TEXT("NULL"),
				Mgr != nullptr ? Mgr->GetProgress01() : -1.0f);
			Check(Mgr != nullptr && Mgr->GetActiveObjectiveId() == FName(TEXT("vault_ring")), TEXT("P2 kills->vault_ring"));
			EnterPhase(3);
		}
		break;

	case 3: // Canyon -> alarm -> hold progress -> jump -> finish.
		if (PhaseTick == 1)
		{
			TeleportPlayer(ARCObjectiveManager::LayoutMetersToWorld(142.0f, 104.0f));
		}
		if (PhaseTick == 30)
		{
			Check(Mgr != nullptr && Mgr->GetActiveObjectiveId() == FName(TEXT("activate_alarm")), TEXT("P3 vault->alarm"));
			TeleportPlayer(ARCObjectiveManager::LayoutMetersToWorld(142.0f, 70.0f));
		}
		if (PhaseTick == 60)
		{
			Check(Mgr != nullptr && Mgr->GetActiveObjectiveId() == FName(TEXT("defend_bridge")), TEXT("P3 alarm->defend"));
			TeleportPlayer(ARCObjectiveManager::LayoutMetersToWorld(179.0f, 45.0f));
		}
		if (PhaseTick == 120)
		{
			UE_LOG(LogRC, Log, TEXT("SMOKE DBG P3-120 active=%s progress=%.2f"),
				Mgr != nullptr ? *Mgr->GetActiveObjectiveId().ToString() : TEXT("NULL"),
				Mgr != nullptr ? Mgr->GetProgress01() : -1.0f);
			Check(Mgr != nullptr && Mgr->GetProgress01() > 0.0f, TEXT("P3 hold progress ticks"));
			if (Mgr != nullptr)
			{
				const bool bJumped = Mgr->JumpToObjective(FName(TEXT("exfiltrate")));
				UE_LOG(LogRC, Log, TEXT("SMOKE DBG P3 jump returned %d"), bJumped ? 1 : 0);
				Check(bJumped, TEXT("P3 jump to exfiltrate"));
			}
			TeleportPlayer(ARCObjectiveManager::LayoutMetersToWorld(216.0f, 17.0f));
		}
		if (PhaseTick == 150)
		{
			FRCObjectiveRow Row;
			const bool bHasRow = Mgr != nullptr && Mgr->GetActiveRow(Row);
			UE_LOG(LogRC, Log, TEXT("SMOKE DBG P3-150 hasRow=%d finished=%d active=%s"),
				bHasRow ? 1 : 0, bChainFinished ? 1 : 0,
				Mgr != nullptr ? *Mgr->GetActiveObjectiveId().ToString() : TEXT("NULL"));
			Check(Mgr != nullptr && !bHasRow && bChainFinished, TEXT("P3 chain finished"));
			EnterPhase(4);
		}
		break;

	case 4: // Trap noise + death -> checkpoint respawn.
		if (PhaseTick == 1)
		{
			TArray<AActor*> Traps;
			UGameplayStatics::GetAllActorsOfClass(this, ARCTrapBase::StaticClass(), Traps);
			for (AActor* A : Traps)
			{
				if (ARCTrapBase* T = Cast<ARCTrapBase>(A))
				{
					if (T->TrapId == FName(TEXT("TRAP_GLASS")))
					{
						T->ForceFire();
						break;
					}
				}
			}
		}
		if (PhaseTick == 10)
		{
			if (URCNoiseSubsystem* Noise = GetWorld()->GetSubsystem<URCNoiseSubsystem>())
			{
				Check(Noise->GetLastNoiseRadius() >= 100.0f, TEXT("P4 glass rang 110m"));
			}
			if (ARCPlayerCharacter* P = GetPlayer())
			{
				FDamageEvent Evt;
				P->TakeDamage(999.0f, Evt, nullptr, nullptr);
			}
		}
		if (PhaseTick == 60)
		{
			ARCPlayerCharacter* P = GetPlayer();
			Check(P != nullptr && !P->IsDead(), TEXT("P4 respawned alive"));
			if (P != nullptr)
			{
				const float DistM = FVector::Dist2D(P->GetActorLocation(),
					ARCObjectiveManager::LayoutMetersToWorld(180.0f, 222.0f)) / 100.0f;
				Check(DistM < 8.0f, FString::Printf(TEXT("P4 respawn at START (%.1fm off)"), DistM));
			}
			if (Mgr != nullptr)
			{
				// START checkpoint saved objective reach_plaza (saved at boot).
				Check(Mgr->GetActiveObjectiveId() == FName(TEXT("reach_plaza")), TEXT("P4 objective restored"));
			}
			Finish();
		}
		break;

	default:
		break;
	}
}

ARCInputProbeRunner::ARCInputProbeRunner()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARCInputProbeRunner::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (PC == nullptr || Pawn == nullptr)
	{
		return;
	}
	if (!bInitialized)
	{
		StartRotation = PC->GetControlRotation();
		StartLocation = Pawn->GetActorLocation();
		bInitialized = true;
		UE_LOG(LogRC, Log, TEXT("INPUTPROBE armed rot=(%.2f,%.2f) locz=%.1f"), StartRotation.Pitch, StartRotation.Yaw, StartLocation.Z);
		return;
	}

	const FRotator NowRot = PC->GetControlRotation();
	const FVector NowLoc = Pawn->GetActorLocation();
	const float YawDelta = FMath::Abs(FRotator::NormalizeAxis(NowRot.Yaw - StartRotation.Yaw));
	const float PitchDelta = FMath::Abs(FRotator::NormalizeAxis(NowRot.Pitch - StartRotation.Pitch));
	MaxAbsYawDegrees = FMath::Max(MaxAbsYawDegrees, YawDelta);
	MaxAbsPitchDegrees = FMath::Max(MaxAbsPitchDegrees, PitchDelta);
	MaxPositiveZCentimeters = FMath::Max(MaxPositiveZCentimeters, NowLoc.Z - StartLocation.Z);
	MaxUpVelocityCentimetersPerSecond = FMath::Max(MaxUpVelocityCentimetersPerSecond, Pawn->GetVelocity().Z);

	++Frames;
	if (Frames == 240)
	{
		const bool bLook = MaxAbsYawDegrees > 5.0f && MaxAbsPitchDegrees > 5.0f;
		const bool bJump = MaxPositiveZCentimeters > 20.0f || MaxUpVelocityCentimetersPerSecond > 100.0f;
		UE_LOG(LogRC, Log, TEXT("INPUTPROBE RESULT look=%d jump=%d yaw=%.2f pitch=%.2f zrise=%.1f zvel=%.1f"),
			bLook ? 1 : 0, bJump ? 1 : 0, MaxAbsYawDegrees, MaxAbsPitchDegrees,
			MaxPositiveZCentimeters, MaxUpVelocityCentimetersPerSecond);
		FPlatformMisc::RequestExit(false);
	}
}

ARCZombieMoveProbeRunner::ARCZombieMoveProbeRunner()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARCZombieMoveProbeRunner::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	++Frames;
	if (!bInitialized)
	{
		if (Frames < 60)
		{
			return;
		}
		for (TActorIterator<ARCZombieCharacter> It(GetWorld()); It; ++It)
		{
			ARCZombieCharacter* Zombie = *It;
			if (!IsValid(Zombie) || Zombie->IsDead())
			{
				continue;
			}
			Zombies.Add(Zombie);
			StartLocations.Add(Zombie->GetActorLocation());
			MaxMoveCm.Add(0.0f);
		}
		bInitialized = true;
		UE_LOG(LogRC, Log, TEXT("ZMOVE armed zombies=%d"), Zombies.Num());
		return;
	}

	int32 ValidCount = 0;
	for (int32 Index = 0; Index < Zombies.Num(); ++Index)
	{
		ARCZombieCharacter* Zombie = Zombies[Index].Get();
		if (!IsValid(Zombie))
		{
			continue;
		}
		++ValidCount;
		const float Moved = FVector::Dist2D(Zombie->GetActorLocation(), StartLocations[Index]);
		MaxMoveCm[Index] = FMath::Max(MaxMoveCm[Index], Moved);
	}

	if (Frames < 660)
	{
		return;
	}

	int32 MovedCount = 0;
	int32 MovingNowCount = 0;
	int32 StationaryCount = 0;
	for (int32 Index = 0; Index < Zombies.Num(); ++Index)
	{
		ARCZombieCharacter* Zombie = Zombies[Index].Get();
		if (!IsValid(Zombie))
		{
			continue;
		}
		if (MaxMoveCm[Index] >= 50.0f)
		{
			++MovedCount;
		}
		else
		{
			++StationaryCount;
			int32 StateValue = -1;
			if (ARCZombieAIController* AI = Cast<ARCZombieAIController>(Zombie->GetController()))
			{
				StateValue = (int32)AI->GetZombieState();
			}
			const FVector Loc = Zombie->GetActorLocation();
			UE_LOG(LogRC, Warning, TEXT("ZMOVE STATIONARY %s maxmove=%.1f vel=%.1f state=%d loc=(%.1f,%.1f,%.1f)"),
				*Zombie->GetName(), MaxMoveCm[Index], Zombie->GetVelocity().Size2D(), StateValue, Loc.X, Loc.Y, Loc.Z);
		}
		if (Zombie->GetVelocity().Size2D() >= 5.0f)
		{
			++MovingNowCount;
		}
	}
	const bool bPass = ValidCount > 0 && MovedCount >= FMath::CeilToInt((float)ValidCount * 0.70f);
	UE_LOG(LogRC, Log, TEXT("ZMOVE RESULT pass=%d total=%d moved=%d movingnow=%d stationary=%d"),
		bPass ? 1 : 0, ValidCount, MovedCount, MovingNowCount, StationaryCount);
	FPlatformMisc::RequestExit(false);
}

ARCZombieChaseProbeRunner::ARCZombieChaseProbeRunner()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARCZombieChaseProbeRunner::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	++Frames;
	if (Frames < 60)
	{
		return;
	}
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		return;
	}

	if (!bArmed)
	{
		ARCZombieCharacter* BestZombie = nullptr;
		FVector BestPlayerLoc = FVector::ZeroVector;
		int32 BestRadius = 0;
		const int32 Radii[] = { 800, 400 };
		// Pass 0 prefers Wolf zombies (fast-variant verification); pass 1 falls
		// back to any zombie so the probe still works when no wolf spawned.
		for (int32 WolfPass = 0; WolfPass < 2 && !BestZombie; ++WolfPass)
		{
			for (TActorIterator<ARCZombieCharacter> It(GetWorld()); It && !BestZombie; ++It)
			{
				ARCZombieCharacter* Zombie = *It;
				ARCZombieAIController* AI = Zombie ? Cast<ARCZombieAIController>(Zombie->GetController()) : nullptr;
				if (!Zombie || Zombie->IsDead() || !AI)
				{
					continue;
				}
				if (WolfPass == 0 && Zombie->ZombieKind != EZombieKind::Wolf)
				{
					continue;
				}
				const FVector ZombieLoc = Zombie->GetActorLocation();
				for (int32 Radius : Radii)
				{
					for (int32 Step = 0; Step < 8 && !BestZombie; ++Step)
					{
						const float Angle = (float)Step * (PI * 0.25f);
						const FVector Candidate = ZombieLoc + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
						Player->SetActorLocation(Candidate, false, nullptr, ETeleportType::TeleportPhysics);
						const FRotator FacePlayer = (Candidate - ZombieLoc).Rotation();
						Zombie->SetActorRotation(FacePlayer);
						AI->SetControlRotation(FacePlayer);
						if (AI->CheckTargetVisible(Player))
						{
							BestZombie = Zombie;
							BestPlayerLoc = Candidate;
							BestRadius = Radius;
							break;
						}
					}
					if (BestZombie)
					{
						break;
					}
				}
			}
		}
		if (!BestZombie)
		{
			UE_LOG(LogRC, Error, TEXT("CHASEPROBE RESULT pass=0 reason=no-visible-placement"));
			FPlatformMisc::RequestExit(false);
			return;
		}
		ProbeZombie = BestZombie;
		Player->SetActorLocation(BestPlayerLoc, false, nullptr, ETeleportType::TeleportPhysics);
		StartDistanceCm = FVector::Dist2D(BestZombie->GetActorLocation(), BestPlayerLoc);
		MinDistanceCm = StartDistanceCm;
		PlacementRadiusCm = BestRadius;
		bArmed = true;
		UE_LOG(LogRC, Log, TEXT("CHASEPROBE armed zombie=%s kind=%d radius=%d dist=%.1f"),
			*BestZombie->GetName(), static_cast<int32>(BestZombie->ZombieKind), BestRadius, StartDistanceCm);
		return;
	}

	ARCZombieCharacter* Zombie = ProbeZombie.Get();
	if (!IsValid(Zombie))
	{
		UE_LOG(LogRC, Error, TEXT("CHASEPROBE RESULT pass=0 reason=zombie-invalid"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	ARCZombieAIController* AI = Cast<ARCZombieAIController>(Zombie->GetController());
	if (!AI)
	{
		UE_LOG(LogRC, Error, TEXT("CHASEPROBE RESULT pass=0 reason=no-ai"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	const float Dist = FVector::Dist2D(Zombie->GetActorLocation(), Player->GetActorLocation());
	MinDistanceCm = FMath::Min(MinDistanceCm, Dist);
	MaxSpeedCmPerSecond = FMath::Max(MaxSpeedCmPerSecond, Zombie->GetVelocity().Size2D());
	LastStateValue = (int32)AI->GetZombieState();
	if (AI->GetZombieState() == ERCZombieState::Chase || AI->GetZombieState() == ERCZombieState::Attack)
	{
		bEnteredChaseOrAttack = true;
	}
	if (Frames < 440)
	{
		return;
	}
	const float ClosingCm = StartDistanceCm - MinDistanceCm;
	const bool bMovedTowardPlayer = ClosingCm >= 200.0f || LastStateValue == (int32)ERCZombieState::Attack;
	const bool bRan = MaxSpeedCmPerSecond >= 150.0f || LastStateValue == (int32)ERCZombieState::Attack;
	const bool bPass = bEnteredChaseOrAttack && bMovedTowardPlayer && bRan;
	UE_LOG(LogRC, Log, TEXT("CHASEPROBE RESULT pass=%d kind=%d state=%d entered=%d maxspeed=%.1f closing=%.1f finaldist=%.1f radius=%d"),
		bPass ? 1 : 0, static_cast<int32>(Zombie->ZombieKind), LastStateValue,
		bEnteredChaseOrAttack ? 1 : 0, MaxSpeedCmPerSecond, ClosingCm, Dist, PlacementRadiusCm);
	FPlatformMisc::RequestExit(false);
}
