// Ruined City -- progress-driven sunset / moonrise lighting director.
//
// The escape route runs south (layout z=222 m, UE X=22200) to north (z=12 m,
// UE X=1200). This actor drives the lighting continuously with player progress
// along that route: late-afternoon sun -> sunset at the city middle -> moonlit
// night at the exit. Debug override: console command `rc.night <0..1>`
// (`rc.night -1` returns to player-driven mode).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCDayNightCycle.generated.h"

class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;
class APostProcessVolume;

UCLASS()
class MYPROJECT_API ARCDayNightCycle : public AActor
{
	GENERATED_BODY()

public:
	ARCDayNightCycle();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Force a progress value (0 = start, 1 = exit). < 0 returns to player-driven. */
	UFUNCTION(BlueprintCallable, Category = "RC|DayNight")
	void SetForcedProgress(float InProgress);

	/** Current effective progress in 0..1 (forced or player-driven). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|DayNight")
	float GetProgress() const { return CurrentProgress; }

	// Layout anchors (cm, UE X): player start z=222 m -> X=22200, exit z=12 m -> X=1200.
	static constexpr float StartX = 22200.0f;
	static constexpr float EndX = 1200.0f;

	// ---- Tuning constants (documented curves; see ApplyProgress) ----
	// DaySunLux: 100000 lux is the empirically validated daytime look for this
	// sky/fog + EV100 10.2 (the legacy 100k-lux daylight screenshots were
	// correct). SkyAtmosphere transmittance at a -28 deg sun eats most of a
	// nominal 3000 lux, which rendered like dusk, so use the proven value.
	static constexpr float DaySunLux = 100000.0f;
	static constexpr float DaySunPitch = -28.0f;   // late afternoon (generator value)
	static constexpr float NightSunPitch = 12.0f;  // below horizon at the exit
	// NightMoonLux: gameplay value, NOT physical (real moonlight ~0.1-0.3 lux).
	// 120 lux so the moonlit night reads clearly under EV100 4.6 (moon sits
	// higher than the sun, so its transmittance is much better). Needs a
	// visual check by the lead: err bright-but-night; easy to tune down.
	static constexpr float NightMoonLux = 120.0f;
	static constexpr float DaySkyIntensity = 0.6f;
	static constexpr float NightSkyIntensity = 0.10f;
	static constexpr float DayEV100 = 10.2f;       // locked daytime EV100 (generator)
	static constexpr float NightEV100 = 4.6f;      // moonlit night, readable

private:
	/** One-time lookup of sun / skylight / fog / post-process by label then class. */
	void ResolveLighting();
	void EnsureMoon();
	void ApplyProgress(float Progress);
	float ComputePlayerProgress() const;

	bool bResolvedSun = false;
	bool bResolvedSky = false;
	bool bResolvedFog = false;
	bool bResolvedPost = false;
	bool bWarnedMissing = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<ADirectionalLight> Sun;
	UPROPERTY(Transient)
	TWeakObjectPtr<ADirectionalLight> Moon;
	UPROPERTY(Transient)
	TWeakObjectPtr<ASkyLight> SkyActor;
	UPROPERTY(Transient)
	TWeakObjectPtr<AExponentialHeightFog> FogActor;
	UPROPERTY(Transient)
	TWeakObjectPtr<APostProcessVolume> PostVolume;

	float SunYaw = -42.0f;        // kept as-is from the level sun
	float CurrentProgress = 0.0f;
	float LastAppliedProgress = -1.0f;
	bool bForcedProgress = false; // true while `rc.night <0..1>` overrides the player
};
