// Ruined City -- Stage 1 feel.
// Frozen interface: stages/stage-1.md ("Input" row) -- runtime-built UInputMappingContext
// (no .uasset): Shift sprint, C toggle-crouch + Ctrl hold-crouch, Space jump, E interact,
// R reload, F flashlight, Q watch, M map/manual, LMB fire, RMB aim. WASD/mouse-look stay
// in the project's existing IMC; this builder owns the action set only.
// Wiring: the controller adds the runtime IMC (ApplyToPlayer, in its BeginPlay);
// the character pulls actions via Get*Action() and binds them in
// SetupPlayerInputComponent. Single caller each; no double-add.
// Web-verified: NewObject<UInputAction>/NewObject<UInputMappingContext> + MapKey/UnmapKey;
// UEnhancedInputLocalPlayerSubsystem::AddMappingContext(IMC, Priority); EInputActionValueType::Boolean.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RCInputBuilder.generated.h"

class APlayerController;
class UInputAction;
class UInputMappingContext;

UCLASS()
class MYPROJECT_API URCInputBuilder : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// The runtime mapping context. Transient (never saved); rebuilt in Initialize().
	UFUNCTION(BlueprintPure, Category = "RC|Input")
	UInputMappingContext* GetMappingContext() const { return MappingContext; }

	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetSprintAction() const { return SprintAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetCrouchToggleAction() const { return CrouchToggleAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetCrouchHoldAction() const { return CrouchHoldAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetJumpAction() const { return JumpAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetInteractAction() const { return InteractAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetReloadAction() const { return ReloadAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetFlashlightAction() const { return FlashlightAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetWatchAction() const { return WatchAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetMapAction() const { return MapAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetFireAction() const { return FireAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetAimAction() const { return AimAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetSelectRifleAction() const { return SelectRifleAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetSelectKnifeAction() const { return SelectKnifeAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetSelectGrenadeAction() const { return SelectGrenadeAction; }
	UFUNCTION(BlueprintPure, Category = "RC|Input") UInputAction* GetQuickSwapWeaponAction() const { return QuickSwapWeaponAction; }

	// Action ids: Sprint, CrouchToggle, CrouchHold, Jump, Interact, Reload,
	// Flashlight, Watch, Map, Fire, Aim.
	UFUNCTION(BlueprintCallable, Category = "RC|Input")
	UInputAction* GetActionById(FName ActionId) const;

	// Fixed display order for remap screens.
	UFUNCTION(BlueprintPure, Category = "RC|Input")
	TArray<FName> GetAllActionIds() const;

	UFUNCTION(BlueprintCallable, Category = "RC|Input")
	TArray<UInputAction*> GetAllActions() const;

	// Adds the runtime context to the local player's EnhancedInput subsystem.
	// RCPlayerController calls this on possession (client side).
	UFUNCTION(BlueprintCallable, Category = "RC|Input")
	bool ApplyToPlayer(APlayerController* PC, int32 Priority = 0);

	// Remap support: swaps the single bound key for one action on the runtime context.
	UFUNCTION(BlueprintCallable, Category = "RC|Input")
	bool RemapAction(FName ActionId, const FKey& NewKey);

	UFUNCTION(BlueprintCallable, Category = "RC|Input")
	void ResetToDefaults();

	UFUNCTION(BlueprintPure, Category = "RC|Input")
	FKey GetDefaultKey(FName ActionId) const;

	UFUNCTION(BlueprintPure, Category = "RC|Input")
	FKey GetCurrentKey(FName ActionId) const;

protected:
	void BuildActions();
	UInputAction* MakeAction(FName ActionId);

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SprintAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CrouchToggleAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CrouchHoldAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ReloadAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlashlightAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> WatchAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MapAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FireAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> AimAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SelectRifleAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SelectKnifeAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SelectGrenadeAction = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> QuickSwapWeaponAction = nullptr;

	// Keeps every action reachable for GC; the per-action members above are typed conveniences.
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInputAction>> ActionsById;

	// Runtime-only remap bookkeeping (rebuilt deterministically; never saved).
	TMap<FName, FKey> DefaultKeys;
	TMap<UInputAction*, FKey> CurrentKeys;
};
