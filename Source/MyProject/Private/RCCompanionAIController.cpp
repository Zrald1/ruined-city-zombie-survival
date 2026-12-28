// Ruined City -- companion follow implementation (Stage 3, solo-authored).
#include "RCCompanionAIController.h"

#include "RCCompanionCharacter.h"
#include "RCPlayerCharacter.h"
#include "RCCoverZone.h"
#include "URCBalanceData.h"
#include "RC.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

ARCompanionAIController::ARCompanionAIController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARCompanionAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	PlayerPawn = nullptr;
	FollowTimer = 0.0f;
	NoLOSTimer = 0.0f;
	if (ARCCompanionCharacter* C = Cast<ARCCompanionCharacter>(InPawn))
	{
		C->ApplyLocomotionSpeeds();
	}
}

void ARCompanionAIController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	FollowTimer -= DeltaTime;
	if (FollowTimer > 0.0f)
	{
		return;
	}
	FollowTimer = FollowTickInterval;
	UpdateFollow();
}

void ARCompanionAIController::RequestRegroup()
{
	bRegroupForced = true;
	FollowTimer = 0.0f; // Re-evaluate on the next tick.
}

FVector ARCompanionAIController::GetSlotOffsetCm(int32 Slot)
{
	// Behind the player (X-), fanning out. Distances stay in the 2.5-5 m band:
	// slots 0/1 ~2.9 m, slots 2/3 ~5.1 m (balance WedgeMin/Max).
	switch (Slot)
	{
	case 0: return FVector(-250.0f, -150.0f, 0.0f);
	case 1: return FVector(-250.0f, 150.0f, 0.0f);
	case 2: return FVector(-450.0f, -250.0f, 0.0f);
	case 3: return FVector(-450.0f, 250.0f, 0.0f);
	default: return FVector(-350.0f, 0.0f, 0.0f);
	}
}

APawn* ARCompanionAIController::ResolvePlayer()
{
	APawn* P = PlayerPawn.Get();
	if (!IsValid(P))
	{
		P = UGameplayStatics::GetPlayerPawn(this, 0);
		PlayerPawn = P;
	}
	return P;
}

bool ARCompanionAIController::IsPlayerHidden() const
{
	APawn* P = const_cast<ARCompanionAIController*>(this)->PlayerPawn.Get();
	if (!IsValid(P))
	{
		return false;
	}
	return ARCCoverZone::IsActorHiddenInAnyCover(GetWorld(), P);
}

bool ARCompanionAIController::IsPlayerCrouched() const
{
	APawn* P = const_cast<ARCompanionAIController*>(this)->PlayerPawn.Get();
	if (const ACharacter* C = Cast<ACharacter>(P))
	{
		return C->IsCrouched();
	}
	return false;
}

// Shared dead check across the follower pawn types (companion NPC and
// player-clone both expose IsDead on their own class).
static bool IsFollowerDead(const APawn* P)
{
	if (const ARCCompanionCharacter* C = Cast<ARCCompanionCharacter>(P))
	{
		return C->IsDead();
	}
	if (const ARCPlayerCharacter* C = Cast<ARCPlayerCharacter>(P))
	{
		return C->IsDead();
	}
	return P == nullptr;
}

void ARCompanionAIController::UpdateCrouchSync(bool bPlayerCrouched, bool bPlayerHidden)
{
	ACharacter* C = Cast<ACharacter>(GetPawn());
	if (!C || IsFollowerDead(C))
	{
		return;
	}
	// Crouch when the player crouches OR when the player is hidden (cover freeze
	// posture). Otherwise stand so the squad can sprint to regroup.
	if (bPlayerCrouched || bPlayerHidden)
	{
		if (!C->IsCrouched())
		{
			C->Crouch();
		}
	}
	else if (C->IsCrouched())
	{
		C->UnCrouch();
	}
}

void ARCompanionAIController::UpdateFollow()
{
	ACharacter* Me = Cast<ACharacter>(GetPawn());
	APawn* Player = ResolvePlayer();
	if (!Me || IsFollowerDead(Me) || !IsValid(Player))
	{
		return;
	}

	const bool bPlayerHidden = IsPlayerHidden();
	const bool bCrouched = IsPlayerCrouched();
	UpdateCrouchSync(bCrouched, bPlayerHidden);

	// LOAD-BEARING cover freeze: hold position, stay crouched, never sprint.
	if (bPlayerHidden && !bRegroupForced)
	{
		StopMovement();
		return;
	}

	// Slot target in world space (player-local offset rotated by player yaw).
	const FRotator PlayerYaw(0.0f, Player->GetActorRotation().Yaw, 0.0f);
	const FVector SlotWorld = Player->GetActorLocation()
		+ PlayerYaw.RotateVector(GetSlotOffsetCm(FollowSlot));
	const float DistCm = FVector::Dist2D(Me->GetActorLocation(), SlotWorld);

	// Speed policy: sprint to regroup, walk otherwise, crouch pace when synced.
	float SpeedMs = 4.2f;
	float SprintMs = 5.8f;
	if (URCBalanceData* B = URCBalanceData::Get(GetWorld()))
	{
		SpeedMs = B->WalkSpeed;
		SprintMs = B->SprintSpeed;
	}
	const bool bFar = DistCm > RegroupDistCm || bRegroupForced;
	if (UCharacterMovementComponent* Move = Me->GetCharacterMovement())
	{
		// Never sprint while the player is hidden (audible discipline).
		const bool bSprint = bFar && !bPlayerHidden;
		Move->MaxWalkSpeed = (bSprint ? SprintMs : SpeedMs) * 100.0f;
	}

	if (DistCm <= SlotAcceptanceCm && !bRegroupForced)
	{
		StopMovement();
		NoLOSTimer = 0.0f;
		return;
	}
	bRegroupForced = false;

	// Anti-strand catchup: too far + no LOS for too long = teleport beside player.
	// (True barrier vaulting is S5 polish; this guarantees the squad never strands.)
	FHitResult Hit;
	FCollisionQueryParams Params(FName(TEXT("RCSquadLOS")), true, Me);
	Params.AddIgnoredActor(Player);
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit,
		Me->GetActorLocation() + FVector(0.0f, 0.0f, 150.0f),
		Player->GetActorLocation() + FVector(0.0f, 0.0f, 150.0f),
		ECC_Visibility, Params) && Hit.bBlockingHit;
	if (DistCm > CatchupDistCm && bBlocked)
	{
		NoLOSTimer += FollowTickInterval;
		if (NoLOSTimer >= CatchupTimeS)
		{
			NoLOSTimer = 0.0f;
			const FVector Catchup = Player->GetActorLocation()
				+ PlayerYaw.RotateVector(FVector(-200.0f, 0.0f, 100.0f));
			Me->SetActorLocation(Catchup, false, nullptr, ETeleportType::TeleportPhysics);
			UE_LOG(LogRC, Log, TEXT("Companion %s catchup teleport (was %.0f cm out)."),
				*Me->GetName(), DistCm);
			return;
		}
	}
	else
	{
		NoLOSTimer = 0.0f;
	}

	MoveToLocation(SlotWorld, SlotAcceptanceCm, true, true, true, true);
}
