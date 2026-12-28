// Ruined City player controller shell (Stage 1). Owns the S5 UMG HUD instance,
// the client toast path, and the interact hook (trace itself is S1-player's).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RCPlayerController.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRCPlayerControllerToast, const FText&, Message);

class UUserWidget;

/** Local player control: HUD widget host, toast receiver, input/interact hooks. */
UCLASS()
class MYPROJECT_API ARCPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ARCPlayerController();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;

	// ---- S5 HUD ----

	/** HUD widget Blueprint class (S5). When set, the shell instantiates it on the local controller. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|HUD")
	TSubclassOf<UUserWidget> HUDWidgetClass;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|HUD")
	UUserWidget* GetHUDWidget() const { return HUDWidget; }

	/** Local toast broadcast; the S5 HUD widget binds. Fed by Client_ShowToast. */
	UPROPERTY(BlueprintAssignable, Category = "RC|HUD")
	FRCPlayerControllerToast OnHUDToast;

	/** Server-to-client toast delivery (called by ARCGameMode::ShowHUDToast fan-out). */
	UFUNCTION(Client, Reliable, BlueprintCallable, Category = "RC|HUD")
	void Client_ShowToast(const FText& Message);

	// ---- Interact hook (trace owned by the S1-player character) ----

	/** Entry point for the E key / touch interact button; forwards to Blueprint + character. */
	UFUNCTION(BlueprintCallable, Category = "RC|Input")
	virtual void RequestInteract();

	/**
	 * C++ hook for extra controller-side bindings (empty in S1). Input contract:
	 * the controller adds the runtime IMC in BeginPlay (ApplyToPlayer); the
	 * character pulls URCInputBuilder actions and binds them itself.
	 */
	virtual void BindRCActions(UInputComponent* InputComponent);

protected:
	/** Live HUD instance (null until a valid HUDWidgetClass is configured by S5). */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "RC|HUD")
	TObjectPtr<UUserWidget> HUDWidget;

	/** Blueprint hook fired by RequestInteract. */
	UFUNCTION(BlueprintImplementableEvent, Category = "RC|Input")
	void K2_OnInteractRequested();
};
