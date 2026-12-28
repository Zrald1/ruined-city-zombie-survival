// Ruined City -- tripwire implementation (Stage 4, solo-authored).
#include "RCTripwireTrap.h"

#include "RC.h"
#include "GameFramework/Character.h"

ARCTripwireTrap::ARCTripwireTrap()
{
	Kind = ERCTrapKind::Tripwire;
	CauseTag = FName(TEXT("TrapWire"));
	TriggerRadiusM = 2.0f;
	TelegraphS = 1.0f;
	KillRadiusM = 2.0f;
}

bool ARCTripwireTrap::ShouldTripFor(AActor* OtherActor) const
{
	// Base filter first (player squad only), then H15: C slides under.
	if (!Super::ShouldTripFor(OtherActor))
	{
		return false;
	}
	if (const ACharacter* C = Cast<ACharacter>(OtherActor))
	{
		return !C->IsCrouched();
	}
	return true;
}

bool ARCTripwireTrap::TryDisarm()
{
	if (GetTrapState() == ERCTrapState::Spent || GetTrapState() == ERCTrapState::Disarmed)
	{
		return false;
	}
	SetDisarmed();
	UE_LOG(LogRC, Log, TEXT("Trap %s disarmed by E."), *TrapId.ToString());
	return true;
}

FText ARCTripwireTrap::InteractPrompt_Implementation() const
{
	if (GetTrapState() == ERCTrapState::Idle || GetTrapState() == ERCTrapState::Telegraph)
	{
		return FText::FromString(TEXT("Disarm wire"));
	}
	return FText::GetEmpty();
}

void ARCTripwireTrap::OnInteract_Implementation(ARCPlayerCharacter* Interactor)
{
	(void)Interactor;
	TryDisarm();
}
