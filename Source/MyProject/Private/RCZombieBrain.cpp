// Ruined City -- zombie FSM implementation. Movement rule: ClearDestination()
// BEFORE Owner->RequestStop() so the Aborted move callback is a no-op; the
// controller also skips forwarding Aborted results. See header for the contract.
#include "RCZombieBrain.h"
#include "RCZombieCharacter.h"
#include "RCAntiStuckComponent.h"

#include "RCZombieAIController.h"
#include "URCBalanceData.h"
#include "NavigationSystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RC.h"

void URCZombieBrain::Init(ARCZombieAIController* InOwner)
{
	OwnerController = InOwner;
	State = ERCZombieState::Wander;
	Target = nullptr;
	LastKnownTargetLocation = FVector::ZeroVector;
	InvestigationPoints.Empty();
	CurrentDest = FVector::ZeroVector;
	bHasDestination = false;
	AttackAvailableTime = 0.0f;
	ScanTimeLeft = 0.0f;
	VisibilityPollLeft = 0.0f;
	StuckTimeLeft = StuckInterval;
	StuckAnchor = FVector::ZeroVector;
	StuckCount = 0;
	ReturnRetries = 0;
	WanderIdleLeft = 0.0f;
	bTargetVisibleNow = false;
	NavRejectCount = 0;
	NavRequestCount = 0;
	LastNavFallbackLogTime = -1000.0f;
	bLoggedNavBroken = false;
	if (APawn* Pawn = BPawn())
	{
		StuckAnchor = Pawn->GetActorLocation();
	}
	ResetQuiet();
}

void URCZombieBrain::TickBrain(float DeltaTime)
{
	if (!OwnerController || !BPawn())
	{
		return;
	}
	// Endless horde: the pawn flag marks a HORDE MEMBER. A member only rushes
	// (permanent chase) once the GLOBAL alarm has been raised by the first
	// zombie that genuinely saw the player; until then it runs the normal FSM
	// (Wander near home + real sight through the controller). IsHordeAlarmed()
	// fails open when there is no spawner, so isolated zombies keep the old
	// always-chase behaviour.
	if (const ARCZombieCharacter* SelfChar = Cast<ARCZombieCharacter>(BPawn()))
	{
		bPermanentChase = SelfChar->bAlwaysChase && SelfChar->IsHordeAlarmRaised();
	}
	if (bPermanentChase)
	{
		TickPermanentChase(DeltaTime);
		return;
	}
	// Global rule: 8 s of quiet in an alert state sends the zombie home.
	if ((State == ERCZombieState::Chase || State == ERCZombieState::Attack
		|| State == ERCZombieState::Investigate)
		&& GetQuietDuration() >= GetReturnTime())
	{
		SetState(ERCZombieState::Return, false);
		return;
	}
	VisibilityPollLeft = FMath::Max(0.0f, VisibilityPollLeft - DeltaTime);
	ReturnCooldownLeft = FMath::Max(0.0f, ReturnCooldownLeft - DeltaTime);
	switch (State)
	{
	case ERCZombieState::Wander:		UpdateWander(DeltaTime);		break;
	case ERCZombieState::Investigate:	UpdateInvestigate(DeltaTime);	break;
	case ERCZombieState::Chase:		UpdateChase(DeltaTime);		break;
	case ERCZombieState::Attack:		UpdateAttack(DeltaTime);		break;
	case ERCZombieState::Return:		UpdateReturn(DeltaTime);		break;
	default:							EnterWander();			break;
	}
	UpdateStuck(DeltaTime);
}

void URCZombieBrain::TickPermanentChase(float DeltaTime)
{
	// Horde contract: every horde zombie runs at the player from spawn, no
	// sight/hearing stimulus required, never dropping to Wander/Investigate/
	// Return and never idling when a path fails.
	APawn* Pawn = BPawn();
	if (!Pawn)
	{
		return;
	}
	// Resolve the player pawn (first player pawn; the horde has a single prey).
	APawn* Prey = nullptr;
	if (UWorld* World = BWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			Prey = PC->GetPawn();
		}
		if (!Prey)
		{
			Prey = UGameplayStatics::GetPlayerPawn(World, 0);
		}
	}
	if (!Prey || Prey == Pawn)
	{
		return;
	}
	// Keep the target locked even if a stimulus dropped it.
	if (Target.Get() != Prey)
	{
		Target = Prey;
		bTargetVisibleNow = false;
	}
	LastKnownTargetLocation = Prey->GetActorLocation();
	ResetQuiet();
	// Force Chase state; EnterChase applies the chase speed + focus + move.
	if (State != ERCZombieState::Chase)
	{
		// Direct assignment + EnterChase: SetState also works but this keeps
		// the transition cheap (no RequestStop churn on the first tick).
		State = ERCZombieState::Chase;
		if (ARCZombieCharacter* SChar = Cast<ARCZombieCharacter>(Pawn))
		{
			if (URCAntiStuckComponent* SAS = SChar->AntiStuck)
			{
				SAS->SetChasing(true, Prey->GetActorLocation() - Pawn->GetActorLocation());
			}
			SChar->ApplyLocomotionSpeed(ERCZombieGait::Chase);
			if (UCharacterMovementComponent* Move = SChar->GetCharacterMovement())
			{
				Move->bOrientRotationToMovement = false;
			}
		}
		ScanTimeLeft = 0.0f;
		EnterChase(false);
		OwnerController->NotifyBrainStateChanged(State);
	}
	PollTargetVisibility();
	OwnerController->FaceTowards(LastKnownTargetLocation, DeltaTime, 10.0f);
	// Chase-speed re-assertion (the character's own Tick does it too; this
	// keeps the value correct even on the frames the actor is tick-thinned).
	if (const ARCZombieCharacter* ZC = Cast<ARCZombieCharacter>(Pawn))
	{
		OwnerController->ApplyMoveSpeed(ZC->GetChaseSpeedMps());
	}
	UpdateChase(DeltaTime);
	UpdateStuck(DeltaTime);
}

void URCZombieBrain::NotifySight(AActor* TargetActor, bool bSensed, const FVector& StimulusLocation)
{
	if (!OwnerController || !OwnerController->IsPreyActor(TargetActor))
	{
		return; // Fellow zombie or non-pawn: never a target.
	}
	if (bSensed)
	{
		if (!OwnerController->IsValidTarget(TargetActor))
		{
			return; // Safe-zone sanctuary still applies; distance no longer vetoes.
		}
		Target = TargetActor;
		LastKnownTargetLocation = TargetActor->GetActorLocation();
		bTargetVisibleNow = true;
		ResetQuiet();
		SetState(ERCZombieState::Chase, true);
	}
	else if (Target.Get() == TargetActor)
	{
		Target = nullptr;
		EnqueueInvestigationPoint(LastKnownTargetLocation);
		SetState(ERCZombieState::Investigate, false);
	}
}

void URCZombieBrain::NotifyHearing(AActor* Instigator, const FVector& StimulusLocation, float Strength)
{
	if (!OwnerController || Strength <= 0.0f)
	{
		return;
	}
	if (Instigator && !OwnerController->IsPreyActor(Instigator))
	{
		return; // Fellow-zombie sounds never pull the horde.
	}
	EnqueueInvestigationPoint(StimulusLocation);
	ResetQuiet();
	if (State == ERCZombieState::Wander || State == ERCZombieState::Return)
	{
		SetState(ERCZombieState::Investigate, false);
	}
}

void URCZombieBrain::NotifyNoiseEvent(const FRCNoiseEvent& Event)
{
	APawn* Pawn = BPawn();
	if (!OwnerController || !Pawn || Event.Radius <= 0.0f)
	{
		return;
	}
	if (Event.Instigator && !OwnerController->IsPreyActor(Event.Instigator)
		&& Event.Instigator != Pawn)
	{
		return; // Zombie-made noise: ignore (also blocks self-chase loops).
	}
	if (Event.Instigator == Pawn)
	{
		return;
	}
	// Strict ring rule: only horde-mates inside the effective ring react.
	const float DistCm = FVector::Dist(Pawn->GetActorLocation(), Event.Origin);
	if (DistCm > Event.Radius * 100.0f)
	{
		return;
	}
	EnqueueInvestigationPoint(Event.Origin);
	ResetQuiet();
	if (State == ERCZombieState::Wander || State == ERCZombieState::Return)
	{
		SetState(ERCZombieState::Investigate, false);
	}
}

void URCZombieBrain::NotifyDamageSense(AActor* DamagedActor, const FVector& StimulusLocation)
{
	if (!OwnerController)
	{
		return;
	}
	// Damage sense carries a location (instigator pos per engine docs); precise
	// self-defense targeting arrives via NotifyDamaged (OnTakeAnyDamage fallback).
	EnqueueInvestigationPoint(StimulusLocation);
	ResetQuiet();
	if (State == ERCZombieState::Wander || State == ERCZombieState::Return
		|| State == ERCZombieState::Investigate)
	{
		SetState(ERCZombieState::Investigate, false);
	}
	(void)DamagedActor;
}

void URCZombieBrain::NotifyDamaged(AActor* DamageCauser, const FVector& CauserLocation)
{
	if (!OwnerController)
	{
		return;
	}
	if (DamageCauser && OwnerController->IsPreyActor(DamageCauser))
	{
		Target = DamageCauser;
		LastKnownTargetLocation = DamageCauser->GetActorLocation();
		bTargetVisibleNow = false; // Visibility poll confirms or demotes.
		ResetQuiet();
		SetState(ERCZombieState::Chase, true);
		return;
	}
	// Unknown/null causer (trap splash): check the spot, do not chase ghosts.
	EnqueueInvestigationPoint(CauserLocation);
	ResetQuiet();
	if (!IsEngaged())
	{
		SetState(ERCZombieState::Investigate, false);
	}
}

void URCZombieBrain::NotifyHordeAlert(const FVector& Location, AActor* Instigator)
{
	if (!OwnerController)
	{
		return;
	}
	if (Instigator && OwnerController->IsValidTarget(Instigator) && !IsEngaged())
	{
		Target = Instigator;
		LastKnownTargetLocation = Instigator->GetActorLocation();
		bTargetVisibleNow = false;
		ResetQuiet();
		SetState(ERCZombieState::Chase, false); // No re-broadcast: one hop only.
		return;
	}
	EnqueueInvestigationPoint(Location);
	ResetQuiet();
	if (State == ERCZombieState::Wander || State == ERCZombieState::Return)
	{
		SetState(ERCZombieState::Investigate, false);
	}
}

void URCZombieBrain::NotifyMoveCompleted(bool bSuccess)
{
	if (!bHasDestination)
	{
		return; // Stale callback (arrived via proximity, or stopped): ignore.
	}
	switch (State)
	{
	case ERCZombieState::Investigate:
		if (bSuccess)
		{
			ArriveInvestigationPoint();
		}
		else
		{
			DropCurrentInvestigationPoint();
		}
		break;
	case ERCZombieState::Wander:
		ClearDestination();
		if (bSuccess && WanderIdleLeft <= 0.0f)
		{
			WanderIdleLeft = FMath::FRandRange(0.5f, 2.0f);
		}
		break;
	case ERCZombieState::Return:
		ClearDestination();
		if (bSuccess)
		{
			SetState(ERCZombieState::Wander, false);
			ResetQuiet();
		}
		else if (++ReturnRetries > 2)
		{
			ReturnCooldownLeft = 5.0f;
			SetState(ERCZombieState::Wander, false);
			ResetQuiet();
		}
		break;
	case ERCZombieState::Chase:
		ClearDestination(); // Re-issued next tick while the target stays valid.
		break;
	default:
		ClearDestination();
		break;
	}
}

float URCZombieBrain::GetQuietDuration() const
{
	const UWorld* World = BWorld();
	if (!World)
	{
		return 0.0f;
	}
	return FMath::Max(0.0f, World->GetTimeSeconds() - LastStimulusTime);
}

void URCZombieBrain::SetState(ERCZombieState NewState, bool bAlertHorde)
{
	if (!OwnerController || NewState == State)
	{
		return;
	}
	ClearDestination();
	OwnerController->RequestStop();
	ScanTimeLeft = 0.0f;
	State = NewState;
	// Anti-stuck follows Chase membership (UpdateChase feeds direction each tick).
	if (APawn* SPawn = BPawn())
	{
		if (ARCZombieCharacter* SChar = Cast<ARCZombieCharacter>(SPawn))
		{
			if (URCAntiStuckComponent* SAS = SChar->AntiStuck)
			{
				SAS->SetChasing(NewState == ERCZombieState::Chase, FVector::ZeroVector);
			}
			if (NewState == ERCZombieState::Chase || NewState == ERCZombieState::Attack)
			{
				SChar->ApplyLocomotionSpeed(ERCZombieGait::Chase);
				if (UCharacterMovementComponent* Move = SChar->GetCharacterMovement())
				{
					Move->bOrientRotationToMovement = false;
				}
			}
			else if (NewState == ERCZombieState::Investigate || NewState == ERCZombieState::Return)
			{
				SChar->ApplyLocomotionSpeed(ERCZombieGait::Investigate);
			}
			else
			{
				SChar->ApplyLocomotionSpeed(ERCZombieGait::Wander);
			}
			if (NewState != ERCZombieState::Chase && NewState != ERCZombieState::Attack)
			{
				if (UCharacterMovementComponent* Move = SChar->GetCharacterMovement())
				{
					Move->bOrientRotationToMovement = true;
				}
			}
		}
	}
	switch (State)
	{
	case ERCZombieState::Wander:		EnterWander();		break;
	case ERCZombieState::Investigate:	EnterInvestigate();	break;
	case ERCZombieState::Chase:		EnterChase(bAlertHorde);	break;
	case ERCZombieState::Attack:		EnterAttack();		break;
	case ERCZombieState::Return:		EnterReturn();		break;
	default:							break;
	}
	OwnerController->NotifyBrainStateChanged(State);
}

void URCZombieBrain::EnterWander()
{
	Target = nullptr;
	OwnerController->SetFocus(nullptr);
	OwnerController->RefreshSightForTarget(nullptr);
}

void URCZombieBrain::EnterInvestigate()
{
	Target = nullptr;
	OwnerController->SetFocus(nullptr);
	OwnerController->RefreshSightForTarget(nullptr);
}

void URCZombieBrain::EnterChase(bool bAlertHorde)
{
	if (!HasValidTarget())
	{
		EnqueueInvestigationPoint(LastKnownTargetLocation);
		State = ERCZombieState::Investigate;
		EnterInvestigate();
		return;
	}
	AActor* T = Target.Get();
	OwnerController->SetFocus(T);
	OwnerController->RefreshSightForTarget(T);
	if (URCBalanceData* B = Balance())
	{
		float ChaseMps = B->ZombieChaseSpeed;
		if (const ARCZombieCharacter* Z = Cast<ARCZombieCharacter>(BPawn()))
		{
			ChaseMps = Z->GetChaseSpeedMps();
		}
		IssueMoveToActor(T, ChaseAcceptanceCm, ChaseMps);
		if (bAlertHorde)
		{
			const float RadiusM = B->ZombieSightRange; // Visual/damage discovery pulls at sight range (noise rings spread separately).
			OwnerController->BroadcastHordeAlert(LastKnownTargetLocation, T, RadiusM);
		}
	}
}

void URCZombieBrain::EnterAttack()
{
	AttackAvailableTime = 0.0f; // Strike immediately on entering range.
	if (HasValidTarget())
	{
		OwnerController->SetFocus(Target.Get());
		OwnerController->RefreshSightForTarget(Target.Get());
	}
}

void URCZombieBrain::EnterReturn()
{
	Target = nullptr;
	ReturnRetries = 0;
	InvestigationPoints.Empty();
	OwnerController->SetFocus(nullptr);
	OwnerController->RefreshSightForTarget(nullptr);
}

void URCZombieBrain::UpdateWander(float DeltaTime)
{
	APawn* Pawn = BPawn();
	URCBalanceData* B = Balance();
	if (!Pawn || !B)
	{
		return;
	}
	if (WanderIdleLeft > 0.0f)
	{
		WanderIdleLeft -= DeltaTime;
	}
	else if (!bHasDestination)
	{
		FVector Point;
		if (PickWanderPoint(Point))
		{
			IssueMoveToLocation(Point, WanderAcceptanceCm, B->ZombieWanderSpeed);
		}
		else
		{
			WanderIdleLeft = 1.0f;
		}
	}
	else if (FVector::Dist2D(Pawn->GetActorLocation(), CurrentDest)
		<= FMath::Max(WanderAcceptanceCm * 1.5f, 150.0f))
	{
		ClearDestination();
		OwnerController->RequestStop();
		WanderIdleLeft = FMath::FRandRange(0.5f, 2.0f);
	}
	UpdateDirectMove(DeltaTime, WanderAcceptanceCm);
	// Lost far from home with a long-quiet trail: go home, then rest.
	if (FVector::Dist2D(Pawn->GetActorLocation(), OwnerController->GetHomeLocation()) > DisplacedRadiusCm
		&& GetQuietDuration() >= GetReturnTime()
		&& ReturnCooldownLeft <= 0.0f)
	{
		SetState(ERCZombieState::Return, false);
	}
}

void URCZombieBrain::UpdateInvestigate(float DeltaTime)
{
	APawn* Pawn = BPawn();
	URCBalanceData* B = Balance();
	if (!Pawn || !B)
	{
		return;
	}
	if (ScanTimeLeft > 0.0f)
	{
		ScanTimeLeft -= DeltaTime;
		OwnerController->ScanRotate(DeltaTime, 70.0f);
		if (ScanTimeLeft <= 0.0f && InvestigationPoints.Num() == 0)
		{
			SetState(ERCZombieState::Wander, false);
		}
		return;
	}
	if (!bHasDestination)
	{
		if (InvestigationPoints.Num() == 0)
		{
			SetState(ERCZombieState::Wander, false);
			return;
		}
		CurrentDest = InvestigationPoints[0];
		if (FVector::Dist2D(Pawn->GetActorLocation(), CurrentDest)
			<= FMath::Max(InvestigateAcceptanceCm * 1.5f, 120.0f))
		{
			ArriveInvestigationPoint();
			return;
		}
		if (!IssueMoveToLocation(CurrentDest, InvestigateAcceptanceCm, B->ZombieInvestigateSpeed))
		{
			DropCurrentInvestigationPoint();
		}
	}
	else if (FVector::Dist2D(Pawn->GetActorLocation(), CurrentDest)
		<= FMath::Max(InvestigateAcceptanceCm * 1.5f, 120.0f))
	{
		ArriveInvestigationPoint();
	}
	UpdateDirectMove(DeltaTime, InvestigateAcceptanceCm);
}

void URCZombieBrain::UpdateChase(float DeltaTime)
{
	APawn* Pawn = BPawn();
	URCBalanceData* B = Balance();
	if (!Pawn || !B)
	{
		return;
	}
	if (!HasValidTarget())
	{
		Target = nullptr;
		EnqueueInvestigationPoint(LastKnownTargetLocation);
		SetState(ERCZombieState::Investigate, false);
		return;
	}
	PollTargetVisibility();
	AActor* T = Target.Get();
	OwnerController->FaceTowards(T->GetActorLocation(), DeltaTime, 10.0f);
	float DistM = BIG_NUMBER;
	if (ARCZombieCharacter* ZC = Cast<ARCZombieCharacter>(Pawn))
	{
		DistM = ZC->GetSurfaceDistanceToM(T);
	}
	if (DistM <= B->ZombieAttackRange
		&& (bTargetVisibleNow || GetQuietDuration() < AttackLostSightTime))
	{
		SetState(ERCZombieState::Attack, false);
		return;
	}
	// Chase-any-distance: the chase follows the target's live position and
	// never drops for lost LOS or being beyond sight range. Target loss is
	// handled above (invalid/dead) or by attack-state transitions.
	LastKnownTargetLocation = T->GetActorLocation();
	// S2 senses-sync: feed anti-stuck; sidestep while stuck instead of pushing.
	if (ARCZombieCharacter* ZC = Cast<ARCZombieCharacter>(Pawn))
	{
		if (URCAntiStuckComponent* AS = ZC->AntiStuck)
		{
			AS->SetChasing(true, T->GetActorLocation() - Pawn->GetActorLocation());
			if (AS->IsStuck())
			{
				const FVector Sidestep = AS->GetUnstickVector();
				if (!Sidestep.IsNearlyZero())
				{
					ClearDestination();
					OwnerController->RequestStop();
					IssueMoveToLocation(Pawn->GetActorLocation() + Sidestep * 300.0f, ChaseAcceptanceCm, ZC->GetChaseSpeedMps());
					return;
				}
			}
		}
	}
	const float ChaseMps = [this, B]() -> float
	{
		if (const ARCZombieCharacter* Z = Cast<ARCZombieCharacter>(BPawn()))
		{
			return Z->GetChaseSpeedMps();
		}
		return B->ZombieChaseSpeed;
	}();
	if (ARCZombieCharacter* ZC = Cast<ARCZombieCharacter>(Pawn))
	{
		if (ZC->ZombieKind == EZombieKind::Wolf)
		{
			UpdateWolfChase(DeltaTime, ZC, T);
			return;
		}
	}
	if (bDirectMoveFallback && bHasDestination)
	{
		CurrentDest = T->GetActorLocation();
		UpdateDirectMove(DeltaTime, ChaseAcceptanceCm);
	}
	else if (!bHasDestination)
	{
		IssueMoveToActor(T, ChaseAcceptanceCm, ChaseMps);
	}
	(void)DeltaTime;
}

// Wolf pursuit: no nav-following and no fixed distance -- free-form direct
// movement with a deterministic zigzag weave plus horde separation steering.
void URCZombieBrain::UpdateWolfChase(float DeltaTime, ARCZombieCharacter* Wolf, AActor* Prey)
{
	APawn* Pawn = Wolf;
	if (!Pawn || !Prey)
	{
		return;
	}
	// Kill any nav request issued on chase entry: the wolf moves free-form.
	OwnerController->RequestStop();
	FVector To = Prey->GetActorLocation() - Pawn->GetActorLocation();
	To.Z = 0.0f;
	const float DistCm = To.Size();
	const FVector Dir = To.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		return;
	}
	const FVector Lateral(-Dir.Y, Dir.X, 0.0f);
	// Deterministic per-wolf weave: wide serpentine far out, tight lunge close.
	const float Seed = float(GetTypeHash(Pawn->GetName()) % 997) * 0.021f;
	const float TimeS = BWorld()->GetTimeSeconds();
	const float Amp = FMath::Clamp(DistCm / 1400.0f, 0.12f, 0.95f);
	FVector Desired = Dir + Lateral * (FMath::Sin(TimeS * 4.6f + Seed) * Amp);
	// Separation: weave around pack members instead of stacking with them.
	FVector Sep = FVector::ZeroVector;
	for (TActorIterator<ARCZombieCharacter> It(BWorld()); It; ++It)
	{
		ARCZombieCharacter* Other = *It;
		if (!Other || Other == Wolf || Other->IsDead())
		{
			continue;
		}
		FVector Away = Pawn->GetActorLocation() - Other->GetActorLocation();
		Away.Z = 0.0f;
		const float GapCm = Away.Size();
		if (GapCm > 1.0f && GapCm < 320.0f)
		{
			Sep += Away * (1.0f - GapCm / 320.0f) / GapCm;
		}
	}
	Desired += Sep * 2.0f;
	Desired.Z = 0.0f;
	if (Desired.Normalize())
	{
		Pawn->AddMovementInput(Desired, 1.0f);
	}
	CurrentDest = Prey->GetActorLocation();
	bHasDestination = true;
	bDirectMoveFallback = true;
	(void)DeltaTime;
}

void URCZombieBrain::UpdateAttack(float DeltaTime)
{
	APawn* Pawn = BPawn();
	URCBalanceData* B = Balance();
	if (!Pawn || !B)
	{
		return;
	}
	if (!HasValidTarget())
	{
		Target = nullptr;
		EnqueueInvestigationPoint(LastKnownTargetLocation);
		SetState(ERCZombieState::Investigate, false);
		return;
	}
	AActor* T = Target.Get();
	float DistM = BIG_NUMBER;
	if (ARCZombieCharacter* ZC = Cast<ARCZombieCharacter>(Pawn))
	{
		DistM = ZC->GetSurfaceDistanceToM(T);
	}
	if (DistM > B->ZombieAttackRange)
	{
		SetState(ERCZombieState::Chase, false);
		return;
	}
	PollTargetVisibility();
	if (!bTargetVisibleNow && GetQuietDuration() >= AttackLostSightTime)
	{
		Target = nullptr;
		EnqueueInvestigationPoint(LastKnownTargetLocation);
		SetState(ERCZombieState::Investigate, false);
		return;
	}
	OwnerController->FaceTowards(T->GetActorLocation(), DeltaTime, 8.0f);
	if (bHasDestination)
	{
		ClearDestination();
		OwnerController->RequestStop();
	}
	const float Now = BWorld()->GetTimeSeconds();
	if (Now >= AttackAvailableTime && OwnerController->PerformAttack(T))
	{
		AttackAvailableTime = Now + B->ZombieAttackCooldown;
		LastKnownTargetLocation = T->GetActorLocation();
		ResetQuiet();
	}
}

void URCZombieBrain::UpdateReturn(float DeltaTime)
{
	APawn* Pawn = BPawn();
	URCBalanceData* B = Balance();
	if (!Pawn || !B)
	{
		return;
	}
	const FVector Home = OwnerController->GetHomeLocation();
	const float ArriveCm = FMath::Max(ReturnAcceptanceCm * 1.5f, 150.0f);
	if (!bHasDestination)
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), Home) <= ArriveCm)
		{
			SetState(ERCZombieState::Wander, false);
			ResetQuiet();
			return;
		}
		if (!IssueMoveToLocation(Home, ReturnAcceptanceCm, B->ZombieInvestigateSpeed)
			&& ++ReturnRetries > 2)
		{
			ReturnCooldownLeft = 5.0f;
			SetState(ERCZombieState::Wander, false);
			ResetQuiet();
		}
	}
	else if (FVector::Dist2D(Pawn->GetActorLocation(), Home) <= ArriveCm)
	{
		SetState(ERCZombieState::Wander, false);
		ResetQuiet();
	}
	UpdateDirectMove(DeltaTime, ReturnAcceptanceCm);
	(void)DeltaTime;
}

void URCZombieBrain::UpdateStuck(float DeltaTime)
{
	if (!bHasDestination || State == ERCZombieState::Attack)
	{
		return;
	}
	APawn* Pawn = BPawn();
	if (!Pawn)
	{
		return;
	}
	StuckTimeLeft -= DeltaTime;
	if (StuckTimeLeft > 0.0f)
	{
		return;
	}
	StuckTimeLeft = StuckInterval;
	const FVector PawnLoc = Pawn->GetActorLocation();
	if (FVector::Dist2D(PawnLoc, StuckAnchor) >= StuckMinMoveCm)
	{
		StuckCount = 0;
		StuckAnchor = PawnLoc;
		return;
	}
	StuckAnchor = PawnLoc;
	if (++StuckCount < 2)
	{
		return;
	}
	// Minimal repath: the next destination uses direct wall-sliding locomotion.
	StuckCount = 0;
	bForceDirectMoveNext = true;
	ClearDestination();
	OwnerController->RequestStop();
	if (State == ERCZombieState::Investigate)
	{
		DropCurrentInvestigationPoint();
	}
	else if (State == ERCZombieState::Wander)
	{
		WanderIdleLeft = 1.0f;
	}
	else if (State == ERCZombieState::Return && ++ReturnRetries > 2)
	{
		SetState(ERCZombieState::Wander, false);
		ResetQuiet();
	}
	UE_LOG(LogRC, Verbose, TEXT("Zombie brain: stuck, repathed in state %d"), (int32)State);
}

void URCZombieBrain::PollTargetVisibility()
{
	if (!HasValidTarget())
	{
		bTargetVisibleNow = false;
		VisibilityPollLeft = 0.0f;
		return;
	}
	// Poll on a 0.3 s timer so a horde does not raycast every frame.
	// Call sites run this every tick; the interval gate lives here.
	if (VisibilityPollLeft > 0.0f)
	{
		return; // Keeps the last result until the next poll tick.
	}
	VisibilityPollLeft = VisibilityPollInterval;
	bTargetVisibleNow = OwnerController->CheckTargetVisible(Target.Get());
	if (bTargetVisibleNow)
	{
		LastKnownTargetLocation = Target->GetActorLocation();
		OwnerController->RefreshSightForTarget(Target.Get());
		ResetQuiet();
	}
}

bool URCZombieBrain::IssueMoveToLocation(const FVector& Dest, float AcceptanceCm, float SpeedMs)
{
	if (!OwnerController || !BPawn())
	{
		return false;
	}
	const bool bForcedDirect = bForceDirectMoveNext;
	bForceDirectMoveNext = false;
	bool bNavAccepted = false;
	if (!bForcedDirect)
	{
		bNavAccepted = OwnerController->RequestMoveToLocation(Dest, AcceptanceCm, SpeedMs);
	}
	bDirectMoveFallback = bForcedDirect || !bNavAccepted;
	LogNavFallback(bNavAccepted);
	if (bDirectMoveFallback)
	{
		OwnerController->ApplyMoveSpeed(SpeedMs);
	}
	CurrentDest = Dest;
	bHasDestination = true;
	StuckAnchor = BPawn() ? BPawn()->GetActorLocation() : Dest;
	StuckTimeLeft = StuckInterval;
	StuckCount = 0;
	return true;
}

bool URCZombieBrain::IssueMoveToActor(AActor* Goal, float AcceptanceCm, float SpeedMs)
{
	if (!OwnerController || !Goal || !BPawn())
	{
		return false;
	}
	const bool bForcedDirect = bForceDirectMoveNext;
	bForceDirectMoveNext = false;
	bool bNavAccepted = false;
	if (!bForcedDirect)
	{
		bNavAccepted = OwnerController->RequestMoveToActor(Goal, AcceptanceCm, SpeedMs);
	}
	bDirectMoveFallback = bForcedDirect || !bNavAccepted;
	LogNavFallback(bNavAccepted);
	if (bDirectMoveFallback)
	{
		OwnerController->ApplyMoveSpeed(SpeedMs);
	}
	CurrentDest = Goal->GetActorLocation();
	bHasDestination = true;
	StuckAnchor = BPawn() ? BPawn()->GetActorLocation() : CurrentDest;
	StuckTimeLeft = StuckInterval;
	StuckCount = 0;
	return true;
}

void URCZombieBrain::LogNavFallback(bool bNavAccepted)
{
	// Nav health: a move request that nav rejected means the brain falls back to
	// direct AddMovementInput steering (still swept by CharacterMovement, so it
	// cannot pass walls -- but it walks into them and stalls). Log at most once
	// per NavFallbackLogInterval per zombie, and escalate to a Warning the first
	// time EVERY request so far has been rejected: that pattern means the
	// navmesh is missing, out of the volume, or not built yet (dynamic nav bakes
	// at runtime), which is a level/navmesh issue, not a brain one.
	++NavRequestCount;
	if (bNavAccepted)
	{
		return;
	}
	++NavRejectCount;
	UWorld* World = BWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;
	const bool bAllRejected = (NavRejectCount == NavRequestCount) && NavRequestCount >= 3;
	const bool bFirstBrokenReport = bAllRejected && !bLoggedNavBroken;
	if (!bFirstBrokenReport && (Now - LastNavFallbackLogTime) < NavFallbackLogInterval)
	{
		return;
	}
	LastNavFallbackLogTime = Now;
	const APawn* Pawn = BPawn();
	const FVector Loc = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	const bool bNavSystemPresent = UNavigationSystemV1::GetCurrent(World) != nullptr;
	const bool bAllMovesRejected = (NavRejectCount == NavRequestCount);
	if (bFirstBrokenReport)
	{
		bLoggedNavBroken = true;
		UE_LOG(LogRC, Warning,
			TEXT("ZombieNavHealth: EVERY move request rejected (%d/%d) for %s at %s state=%d navsys=%d -- navmesh likely missing/unbuilt (level-owned)."),
			NavRejectCount, NavRequestCount, Pawn ? *Pawn->GetName() : TEXT("?"), *Loc.ToString(),
			static_cast<int32>(State), bNavSystemPresent ? 1 : 0);
		return;
	}
	UE_LOG(LogRC, Verbose,
		TEXT("ZombieNavHealth: nav rejected move -> direct fallback (%d/%d rejected) for %s at %s state=%d navsys=%d all_rejected=%d"),
		NavRejectCount, NavRequestCount, Pawn ? *Pawn->GetName() : TEXT("?"), *Loc.ToString(),
		static_cast<int32>(State), bNavSystemPresent ? 1 : 0, bAllMovesRejected ? 1 : 0);
}

void URCZombieBrain::ClearDestination()
{
	bHasDestination = false;
	bDirectMoveFallback = false;
}

void URCZombieBrain::UpdateDirectMove(float DeltaTime, float AcceptanceCm)
{
	(void)DeltaTime;
	if (!bDirectMoveFallback || !bHasDestination)
	{
		return;
	}
	APawn* Pawn = BPawn();
	if (!Pawn)
	{
		return;
	}
	FVector ToDest = CurrentDest - Pawn->GetActorLocation();
	ToDest.Z = 0.0f;
	const float DistCm = ToDest.Size();
	if (DistCm <= FMath::Max(AcceptanceCm, 20.0f))
	{
		return;
	}
	Pawn->AddMovementInput(ToDest / DistCm, 1.0f);
}

void URCZombieBrain::EnqueueInvestigationPoint(const FVector& Point)
{
	for (const FVector& Existing : InvestigationPoints)
	{
		if (FVector::Dist(Existing, Point) <= MergeRadiusCm)
		{
			return; // Merges perception-hearing dups of the same noise event.
		}
	}
	if (bHasDestination && State == ERCZombieState::Investigate
		&& FVector::Dist(CurrentDest, Point) <= MergeRadiusCm)
	{
		return;
	}
	if (InvestigationPoints.Num() >= MaxInvestigationPoints)
	{
		InvestigationPoints.RemoveAt(0); // Fresh intel wins over stale.
	}
	InvestigationPoints.Add(Point);
}

void URCZombieBrain::DropCurrentInvestigationPoint()
{
	if (InvestigationPoints.Num() > 0)
	{
		InvestigationPoints.RemoveAt(0);
	}
	ClearDestination();
}

void URCZombieBrain::ArriveInvestigationPoint()
{
	DropCurrentInvestigationPoint();
	OwnerController->RequestStop();
	ScanTimeLeft = ScanDuration;
}

bool URCZombieBrain::PickWanderPoint(FVector& OutPoint) const
{
	UWorld* World = BWorld();
	if (!World || !OwnerController)
	{
		return false;
	}
	const FVector Home = OwnerController->GetHomeLocation();
	if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
	{
		FNavLocation NavLoc;
		if (NavSys->GetRandomReachablePointInRadius(Home, WanderRadiusCm, NavLoc))
		{
			OutPoint = NavLoc.Location;
			return true;
		}
	}
	// No navmesh answer: small random offset, projected by the move request.
	const float Ang = FMath::FRandRange(0.0f, 2.0f * (float)PI);
	OutPoint = Home + FVector(FMath::Cos(Ang) * 400.0f, FMath::Sin(Ang) * 400.0f, 0.0f);
	return true;
}

void URCZombieBrain::ResetQuiet()
{
	if (UWorld* World = BWorld())
	{
		LastStimulusTime = World->GetTimeSeconds();
	}
}

bool URCZombieBrain::HasValidTarget() const
{
	return OwnerController && OwnerController->IsValidTarget(Target.Get());
}

bool URCZombieBrain::IsEngaged() const
{
	return (State == ERCZombieState::Chase || State == ERCZombieState::Attack) && HasValidTarget();
}

float URCZombieBrain::GetReturnTime() const
{
	if (URCBalanceData* B = Balance())
	{
		return B->ZombieReturnTime;
	}
	return 8.0f;
}

URCBalanceData* URCZombieBrain::Balance() const
{
	return OwnerController ? OwnerController->GetBalance() : nullptr;
}

UWorld* URCZombieBrain::BWorld() const
{
	return OwnerController ? OwnerController->GetWorld() : nullptr;
}

APawn* URCZombieBrain::BPawn() const
{
	return OwnerController ? OwnerController->GetPawn() : nullptr;
}
