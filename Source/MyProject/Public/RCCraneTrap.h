// Ruined City -- crane load trap (Stage 4, solo-authored).
// E3 rail yard: the load swings along SwingLocalA->SwingLocalB and crushes a
// lane (KillHalfWidthCm), not a disc. 0.6 s telegraph (H16): Shift through or
// bait it; strolling the lane is death.
#pragma once

#include "CoreMinimal.h"
#include "RCTrapBase.h"
#include "RCCraneTrap.generated.h"

UCLASS(Blueprintable)
class MYPROJECT_API ARCCraneTrap : public ARCTrapBase
{
	GENERATED_BODY()

public:
	ARCCraneTrap();

	/** Swing lane endpoints, trap-local cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	FVector SwingLocalA = FVector(-800.0f, 0.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	FVector SwingLocalB = FVector(800.0f, 0.0f, 0.0f);

	/** Crush lane half-width (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float KillHalfWidthCm = 150.0f;

protected:
	virtual void FireTrap() override;

private:
	static float DistToSegment2D(const FVector& P, const FVector& A, const FVector& B);
};
