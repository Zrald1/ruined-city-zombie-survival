// Ruined City -- Stage 1 feel.
// Flashlight shell: USceneComponent carrying a shadow-casting USpotLightComponent.
// Frozen spec: 42 m cone, shadows on, toggleable (bound to the F key via RCInputBuilder).
// S4 owns beam VFX/dust and battery behavior; this component owns light state only.
// Attach in the character Blueprint (or C++) to the camera/head socket for a headlamp feel.
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "RCFlashlightComponent.generated.h"

class USpotLightComponent;

UCLASS(ClassGroup = (RC), meta = (BlueprintSpawnableComponent))
class MYPROJECT_API URCFlashlightComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	URCFlashlightComponent();

	virtual void BeginPlay() override;

	UFUNCTION(BlueprintCallable, Category = "RC|Flashlight")
	void ToggleFlashlight();

	UFUNCTION(BlueprintCallable, Category = "RC|Flashlight")
	void SetFlashlightEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "RC|Flashlight")
	bool IsFlashlightEnabled() const { return bFlashlightEnabled; }

	UFUNCTION(BlueprintPure, Category = "RC|Flashlight")
	USpotLightComponent* GetSpotLight() const { return SpotLight; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Flashlight")
	TObjectPtr<USpotLightComponent> SpotLight;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Flashlight")
	bool bStartEnabled = false;

	// Frozen: 42 m beam. Converted to cm for AttenuationRadius.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Flashlight", meta = (ClampMin = "1.0"))
	float BeamRangeM = 42.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Flashlight", meta = (ClampMin = "1.0", ClampMax = "89.0"))
	float OuterConeAngle = 26.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Flashlight", meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float InnerConeAngle = 12.0f;

	// Physical falloff-friendly default (candela-ish); S4 tunes against art Option A exposure.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Flashlight", meta = (ClampMin = "0.0"))
	float Intensity = 2500.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Flashlight")
	FColor LightColor = FColor::White;

private:
	bool bFlashlightEnabled = false;

	void ApplyLightSettings();
	void ApplyEnabledState();
};
