// Ruined City -- canvas HUD: sniper scope reticle while aiming + ammo line.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RCPlayerHUD.generated.h"

UCLASS()
class MYPROJECT_API ARCPlayerHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawScopeReticle(float CenterX, float CenterY, float Radius, float Alpha);
	void DrawAmmoText(float X, float Y);
};
