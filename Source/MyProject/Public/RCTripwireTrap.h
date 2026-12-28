// Ruined City -- tripwire trap (Stage 4, solo-authored).
// D3 barricade wire: crouched pawns slide under (no trip), E-interact disarms
// via the frozen IRCInteractable contract. Standing victims eat the blast.
#pragma once

#include "CoreMinimal.h"
#include "RCTrapBase.h"
#include "RCInteractable.h"
#include "RCTripwireTrap.generated.h"

class ARCPlayerCharacter;

UCLASS(Blueprintable)
class MYPROJECT_API ARCTripwireTrap : public ARCTrapBase, public IRCInteractable
{
	GENERATED_BODY()

public:
	ARCTripwireTrap();

	virtual bool TryDisarm() override;

	// IRCInteractable (E disarm; prompt only while live).
	virtual FText InteractPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(ARCPlayerCharacter* Interactor) override;

protected:
	// Crouched pawns slide under the wire.
	virtual bool ShouldTripFor(AActor* OtherActor) const override;
};
