// Ruined City -- sample-based audio bank (Ruined City asset pass).
// Central place that loads the imported /Game/RuinedCity/Audio SoundWaves and
// plays them through cooldowns + chance rolls so voice lines never overlap or
// spam. Missing assets are a silent no-op (callers keep their own fallbacks).
// Cue names are plain FNames: "vo_hurt", "vo_fire", "sfx_step", ...
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RCGameAudio.generated.h"

class USoundWave;
class USoundAttenuation;
class UAudioComponent;

/** Defined in RCZombieCharacter.h (underlying type uint8). */
enum class EZombieSoundKind : uint8;

/** Variants of one cue (TMap values must be a struct to hold a UPROPERTY array). */
USTRUCT()
struct FRCGameAudioCue
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<USoundWave>> Waves;
};

UCLASS()
class MYPROJECT_API URCGameAudio : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Null-safe accessor; null when the world has no audio subsystem. */
	static URCGameAudio* Get(const UWorld* World);

	/** 2D cue (player voice, weapon sfx, footsteps). Honours per-cue cooldown,
	 *  a global voice gap, chance roll and pitch jitter. True when played. */
	bool Play2D(FName Cue, float Volume = 1.f, float PitchJitter = 0.05f);

	/** Positional zombie vocal at Location: distance attenuated and globally
	 *  rate-capped so a 40-zombie horde never turns into a chorus. Falls back to
	 *  the procedural cue when the sample was not imported. */
	bool PlayZombieVocal(EZombieSoundKind Kind, const FVector& Location);

	/** Quiet 2D city ambience loop; idempotent. */
	void StartAmbience();

	/** Number of waves actually loaded for one cue (0 when the import is missing). */
	int32 GetCueWaveCount(FName Cue) const;

	/** Load one imported wave by asset name ("sfx_rifle_loop"); nullptr if absent. */
	USoundWave* FindWave(const FString& AssetName) const;

private:
	UPROPERTY()
	TMap<FName, FRCGameAudioCue> Cues;

	UPROPERTY()
	TObjectPtr<USoundAttenuation> ZombieAttenuation = nullptr;

	UPROPERTY()
	TObjectPtr<UAudioComponent> AmbienceComponent = nullptr;

	TMap<FName, double> NextAllowed;
	TMap<FName, double> CooldownSeconds;
	TMap<FName, float> CueChance;
	TMap<FName, int32> NextVariant;
	double NextVoiceTime = 0.0;
	double NextZombieGrowlTime = 0.0;
	double NextZombieImpactTime = 0.0;
	bool bAmbienceStarted = false;

	void LoadCue(FName Cue, const TCHAR* const* AssetNames, int32 NumAssets,
		double Cooldown, float Chance);
	USoundWave* LoadWave(const TCHAR* AssetName) const;
	USoundWave* PickWave(FName Cue);
	USoundAttenuation* GetZombieAttenuation();
	double Now() const;
};
