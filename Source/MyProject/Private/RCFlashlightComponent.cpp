// Ruined City -- Stage 1 feel. See RCFlashlightComponent.h.
#include "RCFlashlightComponent.h"

#include "Components/SpotLightComponent.h"

URCFlashlightComponent::URCFlashlightComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	SpotLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("SpotLight"));
	SpotLight->SetupAttachment(this);
}

void URCFlashlightComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyLightSettings();
	bFlashlightEnabled = bStartEnabled;
	ApplyEnabledState();
}

void URCFlashlightComponent::ToggleFlashlight()
{
	SetFlashlightEnabled(!bFlashlightEnabled);
}

void URCFlashlightComponent::SetFlashlightEnabled(bool bEnabled)
{
	bFlashlightEnabled = bEnabled;
	ApplyEnabledState();
}

void URCFlashlightComponent::ApplyLightSettings()
{
	if (SpotLight == nullptr)
	{
		return;
	}
	SpotLight->AttenuationRadius = BeamRangeM * 100.0f;
	SpotLight->OuterConeAngle = OuterConeAngle;
	SpotLight->InnerConeAngle = FMath::Min(InnerConeAngle, OuterConeAngle);
	SpotLight->Intensity = Intensity;
	SpotLight->LightColor = LightColor;
	SpotLight->CastShadows = true;
}

void URCFlashlightComponent::ApplyEnabledState()
{
	if (SpotLight == nullptr)
	{
		return;
	}
	SpotLight->SetVisibility(bFlashlightEnabled);
}
