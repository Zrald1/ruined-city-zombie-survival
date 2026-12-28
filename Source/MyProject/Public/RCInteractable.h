// Ruined City Level 1 -- S1 player: interactable contract (stage-1 frozen interface).
// PRD: E interact/disarm. UX: [E] prompt. This UInterface is implemented by
// objectives, pickups, traps (disarm), doors -- in C++ or Blueprint.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "RCInteractable.generated.h"

class ARCPlayerCharacter; // S1 player-owned; fwd ok (pointer param only).

/** U-part of the dual-class interface pattern (UHT requirement). */
UINTERFACE(MinimalAPI, Blueprintable)
class URCInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * IRCInteractable -- frozen S1 contract (stages/stage-1.md):
 *   FText InteractPrompt()              -- HUD "[E] <prompt>" text (S5 reads this).
 *   OnInteract(ARCPlayerCharacter*)     -- gameplay effect (objectives/pickup/disarm).
 * Call via IRCInteractable::Execute_InteractPrompt/Execute_OnInteract so Blueprint
 * overrides dispatch correctly. Default C++ no-ops are inline: no .cpp owned.
 */
class MYPROJECT_API IRCInteractable
{
	GENERATED_BODY()

public:
	/** Short prompt fragment, e.g. "Take Power Key". Empty = no prompt. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "RC|Interact")
	FText InteractPrompt() const;
	virtual FText InteractPrompt_Implementation() const { return FText::GetEmpty(); }

	/** Fired by ARCPlayerCharacter::TryInteract when the player presses E. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "RC|Interact")
	void OnInteract(ARCPlayerCharacter* Interactor);
	virtual void OnInteract_Implementation(ARCPlayerCharacter* Interactor) {}
};
