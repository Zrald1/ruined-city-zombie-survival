// Ruined City -- Stage 1 feel. See RCInputBuilder.h.
#include "RCInputBuilder.h"

#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"

void URCInputBuilder::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BuildActions();
}

void URCInputBuilder::Deinitialize()
{
	MappingContext = nullptr;
	SprintAction = nullptr;
	CrouchToggleAction = nullptr;
	CrouchHoldAction = nullptr;
	JumpAction = nullptr;
	InteractAction = nullptr;
	ReloadAction = nullptr;
	FlashlightAction = nullptr;
	WatchAction = nullptr;
	MapAction = nullptr;
	FireAction = nullptr;
	AimAction = nullptr;
	SelectRifleAction = nullptr;
	SelectKnifeAction = nullptr;
	SelectGrenadeAction = nullptr;
	QuickSwapWeaponAction = nullptr;
	ActionsById.Empty();
	DefaultKeys.Empty();
	CurrentKeys.Empty();
	Super::Deinitialize();
}

void URCInputBuilder::BuildActions()
{
	MappingContext = NewObject<UInputMappingContext>(this, TEXT("RC_RuntimeIMC"));

	SprintAction = MakeAction(TEXT("Sprint"));
	CrouchToggleAction = MakeAction(TEXT("CrouchToggle"));
	CrouchHoldAction = MakeAction(TEXT("CrouchHold"));
	JumpAction = MakeAction(TEXT("Jump"));
	InteractAction = MakeAction(TEXT("Interact"));
	ReloadAction = MakeAction(TEXT("Reload"));
	FlashlightAction = MakeAction(TEXT("Flashlight"));
	WatchAction = MakeAction(TEXT("Watch"));
	MapAction = MakeAction(TEXT("Map"));
	FireAction = MakeAction(TEXT("Fire"));
	AimAction = MakeAction(TEXT("Aim"));
	SelectRifleAction = MakeAction(TEXT("SelectRifle"));
	SelectKnifeAction = MakeAction(TEXT("SelectKnife"));
	SelectGrenadeAction = MakeAction(TEXT("SelectGrenade"));
	QuickSwapWeaponAction = MakeAction(TEXT("QuickSwapWeapon"));

	DefaultKeys.Add(TEXT("Sprint"), EKeys::LeftShift);
	DefaultKeys.Add(TEXT("CrouchToggle"), EKeys::C);
	DefaultKeys.Add(TEXT("CrouchHold"), EKeys::LeftControl);
	DefaultKeys.Add(TEXT("Jump"), EKeys::SpaceBar);
	DefaultKeys.Add(TEXT("Interact"), EKeys::E);
	DefaultKeys.Add(TEXT("Reload"), EKeys::R);
	DefaultKeys.Add(TEXT("Flashlight"), EKeys::F);
	DefaultKeys.Add(TEXT("Watch"), EKeys::Q);
	DefaultKeys.Add(TEXT("Map"), EKeys::M);
	DefaultKeys.Add(TEXT("Fire"), EKeys::LeftMouseButton);
	DefaultKeys.Add(TEXT("Aim"), EKeys::RightMouseButton);
	DefaultKeys.Add(TEXT("SelectRifle"), EKeys::One);
	DefaultKeys.Add(TEXT("SelectKnife"), EKeys::Two);
	DefaultKeys.Add(TEXT("SelectGrenade"), EKeys::Three);
	DefaultKeys.Add(TEXT("QuickSwapWeapon"), EKeys::Q);

	ResetToDefaults();
}

UInputAction* URCInputBuilder::MakeAction(FName ActionId)
{
	UInputAction* Action = NewObject<UInputAction>(this, ActionId);
	Action->ValueType = EInputActionValueType::Boolean;
	ActionsById.Add(ActionId, Action);
	return Action;
}

UInputAction* URCInputBuilder::GetActionById(FName ActionId) const
{
	if (TObjectPtr<UInputAction> const* Found = ActionsById.Find(ActionId))
	{
		return Found->Get();
	}
	return nullptr;
}

TArray<FName> URCInputBuilder::GetAllActionIds() const
{
	return {
		TEXT("Sprint"), TEXT("CrouchToggle"), TEXT("CrouchHold"), TEXT("Jump"),
		TEXT("Interact"), TEXT("Reload"), TEXT("Flashlight"), TEXT("Watch"),
		TEXT("Map"), TEXT("Fire"), TEXT("Aim"), TEXT("SelectRifle"),
		TEXT("SelectKnife"), TEXT("SelectGrenade"), TEXT("QuickSwapWeapon")
	};
}

TArray<UInputAction*> URCInputBuilder::GetAllActions() const
{
	TArray<UInputAction*> Out;
	Out.Reserve(ActionsById.Num());
	for (FName ActionId : GetAllActionIds())
	{
		if (UInputAction* Action = GetActionById(ActionId))
		{
			Out.Add(Action);
		}
	}
	return Out;
}

bool URCInputBuilder::ApplyToPlayer(APlayerController* PC, int32 Priority)
{
	if (PC == nullptr || MappingContext == nullptr)
	{
		return false;
	}
	ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
	if (LocalPlayer == nullptr)
	{
		return false;
	}
	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (Subsystem == nullptr)
	{
		return false;
	}
	Subsystem->AddMappingContext(MappingContext, Priority);
	return true;
}

bool URCInputBuilder::RemapAction(FName ActionId, const FKey& NewKey)
{
	if (MappingContext == nullptr || !NewKey.IsValid())
	{
		return false;
	}
	UInputAction* Action = GetActionById(ActionId);
	if (Action == nullptr)
	{
		return false;
	}
	// Our runtime context holds exactly one key per action; UnmapKey (not the
	// deprecated UnmapAction) removes the old binding before the new one lands.
	if (FKey const* OldKey = CurrentKeys.Find(Action))
	{
		MappingContext->UnmapKey(Action, *OldKey);
	}
	MappingContext->MapKey(Action, NewKey);
	CurrentKeys.Add(Action, NewKey);
	return true;
}

void URCInputBuilder::ResetToDefaults()
{
	if (MappingContext == nullptr)
	{
		return;
	}
	// Unmap current bindings first so post-remap resets never double-bind.
	TMap<UInputAction*, FKey> OldKeys = CurrentKeys;
	CurrentKeys.Empty();
	for (const TPair<UInputAction*, FKey>& Old : OldKeys)
	{
		if (Old.Key != nullptr)
		{
			MappingContext->UnmapKey(Old.Key, Old.Value);
		}
	}
	for (const TPair<FName, FKey>& Pair : DefaultKeys)
	{
		if (UInputAction* Action = GetActionById(Pair.Key))
		{
			MappingContext->MapKey(Action, Pair.Value);
			CurrentKeys.Add(Action, Pair.Value);
		}
	}
}

FKey URCInputBuilder::GetDefaultKey(FName ActionId) const
{
	if (FKey const* Found = DefaultKeys.Find(ActionId))
	{
		return *Found;
	}
	return EKeys::Invalid;
}

FKey URCInputBuilder::GetCurrentKey(FName ActionId) const
{
	UInputAction* Action = GetActionById(ActionId);
	if (Action != nullptr)
	{
		if (FKey const* Found = CurrentKeys.Find(Action))
		{
			return *Found;
		}
	}
	return EKeys::Invalid;
}
