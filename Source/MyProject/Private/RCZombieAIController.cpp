// Ruined City -- zombie AI controller implementation. Engine-call web notes:
// PeripheralVisionAngleDegrees is a HALF-angle (Epic docs: measured from the
// forward vector, not the whole range), so balance 35 = the spec 70-degree cone.
// Sense branching uses Stimulus.Type == UAISense::GetSenseID<UAISense_X>().
// Noise spread needs no manual fan-out: every zombie controller subscribes to
// OnNoiseEmitted and range-checks the ring itself; BroadcastHordeAlert covers
// visual/damage discovery (mates near the prey join the chase, one hop).
#include "RCZombieAIController.h"

#include "RCZombieBrain.h"
#include "RCZombieCharacter.h"
#include "RCCoverZone.h"
#include "RCNoiseSubsystem.h"
#include "URCBalanceData.h"
#include "RCSafeZone.h"
#include "RC.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Damage.h"
#include "Perception/AISense.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Damage.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/EngineTypes.h"

ARCZombieAIController::ARCZombieAIController()
{
	PrimaryActorTick.bCanEverTick = true;

	Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	DamageConfig = CreateDefaultSubobject<UAISenseConfig_Damage>(TEXT("DamageConfig"));

	// Compiled defaults mirror PRD/balance; OnPossess refreshes from CSV tuning.
	SightConfig->SightRadius = 1800.0f;
	SightConfig->LoseSightRadius = 2000.0f;
	SightConfig->PeripheralVisionAngleDegrees = 35.0f; // HALF-angle: 35 = 70 total.
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	SightConfig->SetMaxAge(2.0f);

	HearingConfig->HearingRange = 12000.0f; // Retuned from balance on possess.
	// Hearing ignores LOS by design: noise rings pass through walls (no flag needed).
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
	HearingConfig->SetMaxAge(2.0f);

	// UAISenseConfig_Damage has no affiliation filter: all damage is sensed.
	DamageConfig->SetMaxAge(5.0f);

	Perception->ConfigureSense(*SightConfig);
	Perception->ConfigureSense(*HearingConfig);
	Perception->ConfigureSense(*DamageConfig);
}

void ARCZombieAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (!InPawn)
	{
		return;
	}
	if (!bHomeOverridden)
	{
		HomeLocation = InPawn->GetActorLocation();
	}
	RefreshSensesFromBalance();
	if (!Brain)
	{
		Brain = NewObject<URCZombieBrain>(this, URCZombieBrain::StaticClass());
	}
	Brain->Init(this);
	if (!bPerceptionBound && Perception)
	{
		Perception->OnTargetPerceptionUpdated.AddDynamic(this,
			&ARCZombieAIController::HandleTargetPerceptionUpdated);
		bPerceptionBound = true;
	}
	SubscribeNoise();
	BindPawnDamage(InPawn);

	// Wake-on-spawn: the battlefield starts hot — feed the player as an initial
	// sight stimulus so the horde engages immediately instead of waiting for
	// the narrow 35-degree vision cone to catch them.
	if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		Brain->NotifySight(PlayerPawn, true, PlayerPawn->GetActorLocation());
	}
}

void ARCZombieAIController::OnUnPossess()
{
	UnbindPawnDamage();
	UnsubscribeNoise();
	Super::OnUnPossess();
}

void ARCZombieAIController::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	UnbindPawnDamage();
	UnsubscribeNoise();
	Super::EndPlay(EndPlayReason);
}

void ARCZombieAIController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Brain)
	{
		Brain->TickBrain(DeltaTime);
	}
	PollManualSight(DeltaTime);
	// Re-apply cover shrink/grow as the focus target hides or emerges.
	SightRefreshLeft -= DeltaTime;
	if (SightRefreshLeft <= 0.0f)
	{
		SightRefreshLeft = 0.5f;
		RefreshSightForTarget(Brain ? Brain->GetTarget() : nullptr);
	}
}

void ARCZombieAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);
	if (Result.Code == EPathFollowingResult::Aborted)
	{
		return; // StopMovement noise; the brain clears destinations before stopping.
	}
	if (Brain)
	{
		Brain->NotifyMoveCompleted(Result.Code == EPathFollowingResult::Success);
	}
}

bool ARCZombieAIController::RequestMoveToLocation(const FVector& Dest, float AcceptanceRadiusCm, float SpeedMs)
{
	if (!GetPawn() || !ApplyMoveSpeed(SpeedMs))
	{
		return false;
	}
	const EPathFollowingRequestResult::Type Result =
		MoveToLocation(Dest, AcceptanceRadiusCm, true, true, true, true);
	return Result != EPathFollowingRequestResult::Failed;
}

bool ARCZombieAIController::RequestMoveToActor(AActor* Goal, float AcceptanceRadiusCm, float SpeedMs)
{
	if (!GetPawn() || !IsValidTarget(Goal) || !ApplyMoveSpeed(SpeedMs))
	{
		return false;
	}
	const EPathFollowingRequestResult::Type Result =
		MoveToActor(Goal, AcceptanceRadiusCm, true, true, true);
	return Result != EPathFollowingRequestResult::Failed;
}

void ARCZombieAIController::RequestStop()
{
	StopMovement();
}

bool ARCZombieAIController::ApplyMoveSpeed(float SpeedMs)
{
	ACharacter* Char = Cast<ACharacter>(GetPawn());
	if (!Char || !Char->GetCharacterMovement())
	{
		return false;
	}
	Char->GetCharacterMovement()->MaxWalkSpeed = FMath::Max(0.0f, SpeedMs) * 100.0f;
	return true;
}

void ARCZombieAIController::FaceTowards(const FVector& WorldLocation, float DeltaTime, float InterpSpeed)
{
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}
	FVector Dir = WorldLocation - ControlledPawn->GetActorLocation();
	Dir.Z = 0.0f;
	if (Dir.SizeSquared() < 1.0f)
	{
		return;
	}
	const FRotator TargetRot(0.0f, Dir.Rotation().Yaw, 0.0f);
	ControlledPawn->SetActorRotation(FMath::RInterpTo(ControlledPawn->GetActorRotation(), TargetRot, DeltaTime, InterpSpeed));
}

void ARCZombieAIController::ScanRotate(float DeltaTime, float DegreesPerSecond)
{
	if (APawn* ControlledPawn = GetPawn())
	{
		ControlledPawn->AddActorLocalRotation(FRotator(0.0f, DegreesPerSecond * DeltaTime, 0.0f));
	}
}

bool ARCZombieAIController::PerformAttack(AActor* Target)
{
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn || !IsValidTarget(Target))
	{
		return false;
	}
	ARCZombieCharacter* Zombie = Cast<ARCZombieCharacter>(ControlledPawn);
	if (!Zombie)
	{
		return false;
	}
	// Single melee path: the character owns windup/strike/recover + telegraphs
	// (OnAttackStarted/OnMeleeStrike); this broadcast stays for AI-side listeners.
	if (!Zombie->TryStartAttack(Target))
	{
		return false;
	}
	OnZombieAttack.Broadcast(this, Target);
	return true;
}

URCBalanceData* ARCZombieAIController::GetBalance() const
{
	return URCBalanceData::Get(GetWorld()); // Never null: falls back to the CDO.
}

ERCZombieState ARCZombieAIController::GetZombieState() const
{
	return Brain ? Brain->GetState() : ERCZombieState::Wander;
}

AActor* ARCZombieAIController::GetTargetActor() const
{
	return Brain ? Brain->GetTarget() : nullptr;
}

void ARCZombieAIController::PollManualSight(float DeltaTime)
{
	ManualSightPollLeft = FMath::Max(0.0f, ManualSightPollLeft - DeltaTime);
	if (ManualSightPollLeft > 0.0f)
	{
		return;
	}
	ManualSightPollLeft = 0.15f;
	APawn* ControlledPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!Brain || !ControlledPawn || !World)
	{
		return;
	}

	AActor* BestTarget = nullptr;
	float BestDistSq = BIG_NUMBER;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Candidate = *It;
		if (!IsPreyActor(Candidate))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(ControlledPawn->GetActorLocation(), Candidate->GetActorLocation());
		if (DistSq >= BestDistSq)
		{
			continue;
		}
		// Chase-any-distance: acquire nearest prey regardless of sight
		// range, facing cone, or LOS. IsValidTarget keeps the prey filter
		// and the safe-zone sanctuary rule.
		if (IsValidTarget(Candidate))
		{
			BestTarget = Candidate;
			BestDistSq = DistSq;
		}
	}
	if (BestTarget)
	{
		Brain->NotifySight(BestTarget, true, BestTarget->GetActorLocation());
	}
}

bool ARCZombieAIController::IsPreyActor(AActor* Actor) const
{
	if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
	{
		return false;
	}
	APawn* ControlledPawn = Cast<APawn>(Actor);
	if (!ControlledPawn || ControlledPawn == GetPawn())
	{
		return false;
	}
	AController* Ctrl = ControlledPawn->GetController();
	if (!Ctrl)
	{
		return false; // Unpossessed pawn (corpse/prop): not prey.
	}
	return !Ctrl->IsA(ARCZombieAIController::StaticClass());
}

bool ARCZombieAIController::IsValidTarget(AActor* Actor) const
{
	// Safe-zone sanctuary: prey inside the beacon field is untouchable.
	return IsPreyActor(Actor) && !ARCSafeZone::IsSafeFromZombies(Actor);
}

float ARCZombieAIController::GetSightRangeCmFor(AActor* Target) const
{
	const URCBalanceData* B = GetBalance();
	const float OpenCm = B ? B->ZombieSightRange * 100.0f : 1800.0f;
	const float CoveredCm = B ? B->ZombieSightCovered * 100.0f : 550.0f;
	return ARCCoverZone::GetSightRangeCm(GetWorld(), Target, OpenCm, CoveredCm);
}

bool ARCZombieAIController::PassesCoverSightGate(AActor* Target) const
{
	const APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn || !IsValidTarget(Target))
	{
		return false;
	}
	return FVector::Dist(ControlledPawn->GetActorLocation(), Target->GetActorLocation())
		<= GetSightRangeCmFor(Target);
}

bool ARCZombieAIController::CheckTargetVisible(AActor* Target) const
{
	APawn* ControlledPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!ControlledPawn || !World || !IsValidTarget(Target))
	{
		return false;
	}
	const FVector PawnLoc = ControlledPawn->GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	const float DistCm = FVector::Dist(PawnLoc, TargetLoc);
	if (DistCm > GetSightRangeCmFor(Target))
	{
		return false;
	}
	if (DistCm > 450.0f) // HTML parity: 360-degree awareness inside 4.5 m; wide cone beyond that.
	{
		FVector ToTarget = TargetLoc - PawnLoc;
		ToTarget.Z = 0.0f;
		FVector Facing = ControlledPawn->GetActorForwardVector();
		Facing.Z = 0.0f;
		if (ToTarget.SizeSquared() < 1.0f || Facing.SizeSquared() < KINDA_SMALL_NUMBER)
		{
			return false;
		}
		ToTarget.Normalize();
		Facing.Normalize();
		// The source game rejects only dot < -0.25 beyond 4.5 m. That is
		// intentionally much wider than the nominal 70-degree design cone and
		// is why nearby zombies notice the player instead of walking past.
		if (FVector::DotProduct(Facing, ToTarget) < -0.25f)
		{
			return false;
		}
	}
	float EyeHeight = 60.0f;
	if (const ACharacter* Char = Cast<ACharacter>(ControlledPawn))
	{
		EyeHeight = Char->BaseEyeHeight;
	}
	FCollisionQueryParams Params(FName(TEXT("RCZombieSight")), true);
	Params.AddIgnoredActor(ControlledPawn);
	FHitResult Hit;
	const bool bBlocked = World->LineTraceSingleByChannel(Hit,
		PawnLoc + FVector(0.0f, 0.0f, EyeHeight),
		TargetLoc + FVector(0.0f, 0.0f, 50.0f), ECC_Visibility, Params);
	return !bBlocked || Hit.GetActor() == Target;
}

void ARCZombieAIController::RefreshSightForTarget(AActor* Target)
{
	if (!SightConfig || !Perception)
	{
		return;
	}
	URCBalanceData* B = GetBalance();
	const float OpenCm = B ? B->ZombieSightRange * 100.0f : 1800.0f;
	const float CoveredCm = B ? B->ZombieSightCovered * 100.0f : 550.0f;
	const float Desired = Target
		? ARCCoverZone::GetSightRangeCm(GetWorld(), Target, OpenCm, CoveredCm)
		: OpenCm;
	if (FMath::IsNearlyEqual(SightConfig->SightRadius, Desired, 1.0f))
	{
		return;
	}
	SightConfig->SightRadius = Desired;
	SightConfig->LoseSightRadius = Desired + 200.0f;
	Perception->ConfigureSense(*SightConfig);
}

void ARCZombieAIController::BroadcastHordeAlert(const FVector& Location, AActor* AlertInstigator, float RadiusM)
{
	UWorld* World = GetWorld();
	if (!World || RadiusM <= 0.0f)
	{
		return;
	}
	const float RadiusCm = RadiusM * 100.0f;
	for (TActorIterator<ARCZombieAIController> It(World); It; ++It)
	{
		ARCZombieAIController* Other = *It;
		if (!Other || Other == this || Other->IsActorBeingDestroyed() || !Other->GetPawn())
		{
			continue;
		}
		if (FVector::Dist(Other->GetPawn()->GetActorLocation(), Location) <= RadiusCm)
		{
			Other->ReceiveHordeAlert(Location, AlertInstigator);
		}
	}
}

void ARCZombieAIController::ReceiveHordeAlert(const FVector& Location, AActor* AlertInstigator)
{
	if (Brain)
	{
		Brain->NotifyHordeAlert(Location, AlertInstigator);
	}
}

void ARCZombieAIController::NotifyBrainStateChanged(ERCZombieState NewState)
{
	OnZombieStateChanged.Broadcast(this, NewState);
}

void ARCZombieAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!Brain)
	{
		return;
	}
	const FAISenseID SightID = UAISense::GetSenseID<UAISense_Sight>();
	const FAISenseID HearingID = UAISense::GetSenseID<UAISense_Hearing>();
	const FAISenseID DamageID = UAISense::GetSenseID<UAISense_Damage>();
	if (Stimulus.Type == SightID)
	{
		Brain->NotifySight(Actor, Stimulus.WasSuccessfullySensed(), Stimulus.StimulusLocation);
	}
	else if (Stimulus.Type == HearingID)
	{
		if (Stimulus.WasSuccessfullySensed())
		{
			Brain->NotifyHearing(Actor, Stimulus.StimulusLocation, Stimulus.Strength);
		}
	}
	else if (Stimulus.Type == DamageID)
	{
		if (Stimulus.WasSuccessfullySensed())
		{
			Brain->NotifyDamageSense(Actor, Stimulus.StimulusLocation);
		}
	}
}

void ARCZombieAIController::HandleNoiseEmitted(const FRCNoiseEvent& NoiseEvent)
{
	if (Brain)
	{
		Brain->NotifyNoiseEvent(NoiseEvent);
	}
}

void ARCZombieAIController::HandlePawnDamaged(AActor* DamagedActor, float Damage,
	const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	if (!Brain || DamagedActor != GetPawn())
	{
		return;
	}
	const FVector Loc = DamageCauser
		? DamageCauser->GetActorLocation()
		: DamagedActor->GetActorLocation();
	Brain->NotifyDamaged(DamageCauser, Loc);
	(void)Damage;
	(void)DamageType;
	(void)InstigatedBy;
}

void ARCZombieAIController::SubscribeNoise()
{
	if (bNoiseSubscribed)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (URCNoiseSubsystem* Sub = World->GetSubsystem<URCNoiseSubsystem>())
		{
			Sub->OnNoiseEmitted.AddDynamic(this, &ARCZombieAIController::HandleNoiseEmitted);
			bNoiseSubscribed = true;
		}
	}
}

void ARCZombieAIController::UnsubscribeNoise()
{
	if (!bNoiseSubscribed)
	{
		return;
	}
	bNoiseSubscribed = false;
	if (UWorld* World = GetWorld())
	{
		if (URCNoiseSubsystem* Sub = World->GetSubsystem<URCNoiseSubsystem>())
		{
			Sub->OnNoiseEmitted.RemoveDynamic(this, &ARCZombieAIController::HandleNoiseEmitted);
		}
	}
}

void ARCZombieAIController::BindPawnDamage(APawn* InPawn)
{
	if (bDamageBound || !InPawn)
	{
		return;
	}
	InPawn->OnTakeAnyDamage.AddDynamic(this, &ARCZombieAIController::HandlePawnDamaged);
	BoundPawn = InPawn;
	bDamageBound = true;
}

void ARCZombieAIController::UnbindPawnDamage()
{
	if (!bDamageBound)
	{
		return;
	}
	bDamageBound = false;
	if (BoundPawn.IsValid())
	{
		BoundPawn->OnTakeAnyDamage.RemoveDynamic(this, &ARCZombieAIController::HandlePawnDamaged);
	}
	BoundPawn = nullptr;
}

void ARCZombieAIController::RefreshSensesFromBalance()
{
	URCBalanceData* B = GetBalance();
	if (!B || !SightConfig || !HearingConfig || !DamageConfig || !Perception)
	{
		return;
	}
	SightConfig->SightRadius = B->ZombieSightRange * 100.0f;
	SightConfig->LoseSightRadius = B->ZombieSightRange * 100.0f + 200.0f;
	SightConfig->PeripheralVisionAngleDegrees = B->ZombieSightHalfAngle; // Half-angle.
	float LoudestM = B->NoiseGlass;
	LoudestM = FMath::Max(LoudestM, B->NoisePistol);
	LoudestM = FMath::Max(LoudestM, B->NoiseTripwireBlast);
	LoudestM = FMath::Max(LoudestM, B->NoiseSiren);
	LoudestM = FMath::Max(LoudestM, B->NoiseSprint);
	LoudestM = FMath::Max(LoudestM, B->NoiseVaultAlarm);
	HearingConfig->HearingRange = LoudestM * 100.0f + 1000.0f; // Margin; events cap range.
	Perception->ConfigureSense(*SightConfig);
	Perception->ConfigureSense(*HearingConfig);
	Perception->ConfigureSense(*DamageConfig);
}
