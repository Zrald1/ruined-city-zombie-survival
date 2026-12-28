// Ruined City -- central noise bus (Stage-1 FROZEN interface, all stages obey):
// EmitNoise(FVector, float Radius, float Intensity 0-1, ERCNoiseSource) feeds AI
// hearing (UAISense_Hearing::ReportNoiseEvent) + the OnNoiseEmitted delegate that
// the ring pool, minimap, and HUD meter subscribe to.
#pragma once

#include "CoreMinimal.h"
#include "RCNoiseTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "RCNoiseSubsystem.generated.h"

class URCBalanceData;

UCLASS()
class MYPROJECT_API URCNoiseSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * FROZEN stage-1 signature. Radius in meters (full-design radius, e.g. walk
	 * 10 m); Intensity 0-1 scales it. Effective audible range = Radius x Intensity
	 * (x0.25 cover when the instigator is HIDDEN). Intensity <= 0 still broadcasts
	 * the event (rings/minimap show a blip) but skips the AI hearing report.
	 */
	UFUNCTION(BlueprintCallable, Category = "RC|Noise")
	void EmitNoise(FVector Origin, float Radius, float Intensity, ERCNoiseSource Source);

	/** Extended overload attributing the noise to an actor (cover + AI instigator). */
	UFUNCTION(BlueprintCallable, Category = "RC|Noise")
	void EmitNoiseFromInstigator(FVector Origin, float Radius, float Intensity,
		ERCNoiseSource Source, AActor* Instigator, FName Tag = NAME_None);

	/** Rings, minimap feed, HUD meter, AI/debug listeners subscribe here. */
	UPROPERTY(BlueprintAssignable, Category = "RC|Noise")
	FOnRCNoiseEmitted OnNoiseEmitted;

	/** HIDDEN/LOUD chip calc (PRD HUD): LOUD wins over HIDDEN. */
	UFUNCTION(BlueprintPure, Category = "RC|Noise")
	ERCStealthState CalcStealthState(bool bIsHidden, float EffectiveNoiseRadius) const;

	/** HUD noise meter 0-1: last intensity, linearly decayed over NoiseMeterDecayTime. */
	UFUNCTION(BlueprintPure, Category = "RC|Noise")
	float GetNoiseMeter01() const;

	/** Subsystem-owned balance (CSV-loaded in Initialize; never null afterwards). */
	UFUNCTION(BlueprintPure, Category = "RC|Noise")
	URCBalanceData* GetBalance() const { return Balance; }

	/** Last effective noise radius in meters (for AI debug / minimap). */
	UFUNCTION(BlueprintPure, Category = "RC|Noise")
	float GetLastNoiseRadius() const { return LastNoiseRadius; }

private:
	UPROPERTY()
	TObjectPtr<URCBalanceData> Balance = nullptr;

	float LastNoiseTime = -1000.0f;
	float LastNoiseIntensity = 0.0f;
	float LastNoiseRadius = 0.0f;

	float ApplyCoverMultiplier(const AActor* Instigator, float Radius) const;
	static FName TagForSource(ERCNoiseSource Source);
};
