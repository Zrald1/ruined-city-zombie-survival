// Ruined City -- glass field trap (Stage 4, solo-authored).
// B3 shattered alleys: NON-LETHAL. Tripping a pane rings a 110 m dinner bell
// (H9) and re-arms on fresh panes (H10 repeats). The horde is the weapon.
#pragma once

#include "CoreMinimal.h"
#include "RCTrapBase.h"
#include "RCGlassTrap.generated.h"

UCLASS(Blueprintable)
class MYPROJECT_API ARCGlassTrap : public ARCTrapBase
{
	GENERATED_BODY()

public:
	ARCGlassTrap();

protected:
	// Noise only: no victims, ever.
	virtual void FireTrap() override;
};
