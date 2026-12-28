// Ruined City player controller shell implementation (Stage 1).
#include "RCPlayerController.h"
#include "RC.h"
#include "RCCameraManager.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "RCInputBuilder.h"
#include "RCPlayerCharacter.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"

ARCPlayerController::ARCPlayerController()
{
	PlayerCameraManagerClass = ARCCameraManager::StaticClass();
}

void ARCPlayerController::BeginPlay()
{
	Super::BeginPlay();
	// RC input layers moved to OnPossess: they must only exist while the
	// pawn is an RCPlayerCharacter. Applied unconditionally they swallow
	// Space/C/R/Q/Shift at priority 1 even when a non-RC pawn (the
	// SoldierKit hero) is possessed — its own priority-0 context goes dead.

	if (IsLocalController() && HUDWidgetClass)
	{
		HUDWidget = CreateWidget<UUserWidget>(this, HUDWidgetClass);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport();
			UE_LOG(LogRC, Log, TEXT("RC HUD widget created: %s"), *HUDWidgetClass->GetName());
		}
		else
		{
			UE_LOG(LogRC, Warning, TEXT("RC HUD widget creation failed for class %s"), *HUDWidgetClass->GetName());
		}
	}
}

void ARCPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	FRotator LevelRotation = GetControlRotation();
	LevelRotation.Pitch = 0.0f;
	LevelRotation.Roll = 0.0f;
	SetControlRotation(LevelRotation);
	// RC input layers only while the pawn is an RCPlayerCharacter.
	if (IsLocalController() && Cast<ARCPlayerCharacter>(InPawn))
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URCInputBuilder* Builder = GI->GetSubsystem<URCInputBuilder>())
			{
				Builder->ApplyToPlayer(this, 1);
			}
		}
		if (ULocalPlayer* LP = GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* EISub =
				LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				if (UInputMappingContext* MoveIMC = LoadObject<UInputMappingContext>(
					nullptr, TEXT("/Game/Input/IMC_Default.IMC_Default")))
				{
					EISub->AddMappingContext(MoveIMC, 0);
				}
				if (UInputMappingContext* MouseLookIMC = LoadObject<UInputMappingContext>(
					nullptr, TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook")))
				{
					EISub->AddMappingContext(MouseLookIMC, 0);
				}
			}
		}
	}
}

void ARCPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	BindRCActions(InputComponent);
}

void ARCPlayerController::BindRCActions(UInputComponent* InInputComponent)
{
	// Intentionally empty in S1; see header.
	(void)InInputComponent;
}

void ARCPlayerController::RequestInteract()
{
	UE_LOG(LogRC, Verbose, TEXT("RCPlayerController::RequestInteract"));
	K2_OnInteractRequested();
	if (ARCPlayerCharacter* PlayerPawn = Cast<ARCPlayerCharacter>(GetPawn()))
	{
		PlayerPawn->TryInteract();
	}
}

void ARCPlayerController::Client_ShowToast_Implementation(const FText& Message)
{
	OnHUDToast.Broadcast(Message);
}
