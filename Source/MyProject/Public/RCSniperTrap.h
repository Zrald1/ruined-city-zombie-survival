// Ruined City -- sniper nest trap (Stage 4, solo-authored).
// C1/D1 overpass: re-aims every ResetDelayS and fires only at UNCOVERED
// victims (cover check per victim; hidden pawns hear the crack but live).
// 1.5 s telegraph (H14): cover to cover, no sightseeing.
#pragma once

#include "CoreMinimal.h"
#include "RCTrapBase.h"
#include "RCSniperTrap.generated.h"

UCLASS(Blueprintable)
class MYPROJECT_API ARCSniperTrap : public ARCTrapBase
{
	GENERATED_BODY()

public:
	ARCSniperTrap();

protected:
	virtual void FireTrap() override;
};
