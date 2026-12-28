// Ruined City -- all tuning numbers (PRD + html-extract) as UPROPERTYs + CSV loader.
// Canonical file: Content/RuinedCity/Layout/Balance.csv ("Key,Value" lines, # comments).
// No .uasset files: constructed at runtime with NewObject<URCBalanceData>() by the
// noise subsystem, then LoadFromDefaultCSV(). Defaults below == PRD/stage-1 values
// so the game plays correctly even when the CSV is missing (e.g. bad cook).
#pragma once

#include "CoreMinimal.h"
#include "URCBalanceData.generated.h"

UCLASS(BlueprintType, Blueprintable)
class MYPROJECT_API URCBalanceData : public UObject
{
	GENERATED_BODY()

public:
	URCBalanceData();

	// ---- Player (PRD: walk 4.2 / sprint 5.8 / crouch 2.0 m/s, HP 100) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Player")
	float WalkSpeed = 4.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Player")
	float SprintSpeed = 5.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Player")
	float CrouchSpeed = 2.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Player")
	int32 MaxHP = 100;
	/** Stamina seconds of sprint before EXHAUSTED (PRD: cross plaza once). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Player")
	float StaminaSprintTime = 9.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Player")
	float StaminaRegenTime = 5.0f;
	/** Stage-1 frozen: EXHAUSTED slow duration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Player")
	float ExhaustSlowTime = 15.0f;

	// ---- Noise radii, meters (PRD + stage-1 ranges; defaults at PRD values) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoiseCrouch = 3.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoiseWalk = 10.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoiseSprint = 28.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoisePistol = 90.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoiseGlass = 110.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoiseTripwireBlast = 100.0f;
	/** Stage-1 frozen 38 m (PRD text said 35 m; frozen wins). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoiseVaultAlarm = 38.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoiseSiren = 65.0f;
	/** Effective noise radius >= this flips the stealth chip to LOUD. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float LoudThresholdRadius = 28.0f;
	/** Seconds for the HUD noise meter to decay 1 -> 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float NoiseMeterDecayTime = 2.0f;

	// ---- Zombies (PRD: wander 1.1 / investigate 2.2 / chase 3.1 m/s) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieWanderSpeed = 1.1f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieInvestigateSpeed = 2.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieChaseSpeed = 3.1f;
	/** Wolf-variant chase speed; must exceed 2x SprintSpeed (>=11.6). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float WolfChaseSpeed = 12.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieSightRange = 18.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieSightHalfAngle = 35.0f; // Half of the spec 70-degree full-cone FOV.
	/** Stage-1 frozen 5.5 m (PRD text said 5 m; frozen wins). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieSightCovered = 5.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieAttackRange = 1.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieAttackDamage = 25.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieAttackCooldown = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Zombie")
	float ZombieReturnTime = 8.0f;

	// ---- Cover (stage-1 frozen: noise x0.25; PRD said 0.15x -- frozen wins) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Cover")
	float CoverNoiseMultiplier = 0.25f;

	// ---- Traps (research/html-extract.md, exact measured values) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float TrapDamage = 999.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float CollapseRadius = 3.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float CollapseDelay = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float GlassRadius = 4.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float GlassCooldown = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float GasRadius = 6.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float GasDetonationDelay = 0.1f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float GasKillRange = 18.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float CanalRadius = 6.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float CanalPulseCycle = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float CanalResidualDps = 40.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float SniperRadius = 8.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float SniperExposureTime = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float SniperDecayMultiplier = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float TripwireRadius = 3.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float TripwirePromptRange = 4.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float TripwireKillInset = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float CraneRadius = 4.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float CraneScreechDelay = 0.6f;

	// ---- Combat / pickups (PRD: pistol 12 mag, medkit 50) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Combat")
	int32 PistolMagSize = 12;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Combat")
	float MedkitHeal = 50.0f;

	// ---- Companions (PRD: wedge 2.5-5 m) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	float WedgeMinDist = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	float WedgeMaxDist = 5.0f;

	/** Absolute editor path of the canonical CSV (ProjectContentDir-based). */
	UFUNCTION(BlueprintCallable, Category = "RC|Balance")
	static FString GetDefaultBalancePath();

	/**
	 * Load canonical CSV (falls back to <ProjectDir>/RuinedCity/Layout/Balance.csv
	 * for packaged builds where Content lives in a pak; see UE packaging docs).
	 * Missing file / bad lines keep compiled defaults; returns false only when no
	 * file was found at all.
	 */
	UFUNCTION(BlueprintCallable, Category = "RC|Balance")
	bool LoadFromDefaultCSV();

	/** Load an explicit absolute CSV path; OutError describes failures/warnings. */
	bool LoadFromCSV(const FString& AbsolutePath, FString& OutError);

	/** Write current values as the canonical CSV (for the layout agent / cooks). */
	UFUNCTION(BlueprintCallable, Category = "RC|Balance")
	bool WriteDefaultCSV(FString& OutError);

	/** Restore compiled PRD/stage-1 defaults. */
	UFUNCTION(BlueprintCallable, Category = "RC|Balance")
	void ResetToDefaults();

	/** Fetch the subsystem-owned instance for a world (never null in game worlds). */
	static URCBalanceData* Get(const UWorld* World);

private:
	bool ApplyKeyValue(const FString& Key, const FString& Value);
	void AppendAllRows(TArray<FString>& OutLines) const;
};
