// Ruined City -- Stage 1 feel. See RCFootstepComponent.h.
#include "RCFootstepComponent.h"

#include "RCGameAudio.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

URCFootstepComponent::URCFootstepComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void URCFootstepComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* Owner = GetOwner())
	{
		LastLocation = Owner->GetActorLocation();
	}
}

void URCFootstepComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
	if (Character == nullptr || Move == nullptr)
	{
		return;
	}

	const FVector Location = Character->GetActorLocation();
	const FVector Velocity = Character->GetVelocity();
	const float HorizontalSpeed = Velocity.Size2D();
	const bool bAirborne = Move->IsFalling();
	const bool bCrouched = Move->IsCrouching();

	if (bWasAirborne && !bAirborne)
	{
		OnLanded.Broadcast(FMath::Abs(LastVerticalSpeed));
	}
	bWasAirborne = bAirborne;
	LastVerticalSpeed = Velocity.Z;

	if (bAirborne || HorizontalSpeed < MinStepSpeed)
	{
		// No accumulation while airborne or stationary: steps resume cleanly on re-entry.
		LastLocation = Location;
		DistanceSinceStep = 0.0f;
		return;
	}

	DistanceSinceStep += FVector::Dist2D(Location, LastLocation);
	LastLocation = Location;

	const bool bSprinting = bSprintingFlag || HorizontalSpeed >= SprintSpeedThreshold;
	const float StepDistance = bCrouched ? StepDistanceCrouch : (bSprinting ? StepDistanceSprint : StepDistanceWalk);

	if (DistanceSinceStep >= StepDistance)
	{
		DistanceSinceStep = 0.0f;
		LastStepInfo.Speed = HorizontalSpeed;
		LastStepInfo.bAirborne = false;
		LastStepInfo.bCrouched = bCrouched;
		LastStepInfo.bSprinting = bSprinting;
		LastStepInfo.Location = Location;
		OnFootstep.Broadcast(LastStepInfo);
		// Own footsteps (2D): random variant, pitch jitter, quieter when crouched.
		const APawn* OwnerPawn = Cast<APawn>(GetOwner());
		if (OwnerPawn == nullptr || OwnerPawn->IsPlayerControlled())
		{
			if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
			{
				const float Volume = bCrouched ? 0.35f : (bSprinting ? 0.9f : 0.65f);
				Audio->Play2D(FName(TEXT("sfx_step")), Volume, 0.12f);
			}
		}
	}
}
