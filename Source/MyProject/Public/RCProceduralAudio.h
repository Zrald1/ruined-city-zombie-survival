// Ruined City -- procedural audio (Stage 4, solo-authored).
// Zero-asset sound: every cue is synthesized at init into 22050 Hz mono 16-bit
// PCM queued into USoundWaveProcedural (QueueAudio pattern per UE community
// docs), then played positional (traps/zombies/siren) or 2D (UI/chime).
// Deterministic seeds: the same cue sounds identical every run.
#pragma once

#include "CoreMinimal.h"
#include "RCTrapBase.h"
#include "RCZombieCharacter.h"
#include "Sound/SoundWaveProcedural.h"
#include "Subsystems/WorldSubsystem.h"
#include "RCProceduralAudio.generated.h"

/** Procedural wave with version-proof init (USoundWave::SampleRate is protected). */
UCLASS(NotBlueprintable)
class MYPROJECT_API URCProceduralWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	void InitWave(int32 InSampleRate, int32 InChannels, float InDuration)
	{
		SampleRate = InSampleRate;
		NumChannels = InChannels;
		Duration = InDuration;
	}
};

UCLASS()
class MYPROJECT_API URCProceduralAudio : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Trap fire cue by kind, positional. */
	void PlayTrapSound(ERCTrapKind Kind, const FVector& Location);

	/** E2 yard siren (6 s wail), positional. */
	void PlaySiren(const FVector& Location);

	/** Zombie vocal cue, positional, with pitch jitter. */
	void PlayZombieSound(EZombieSoundKind Kind, const FVector& Location);

	/** Checkpoint chime (2D). */
	void PlayCheckpointChime();

	/** UI blip (2D). */
	void PlayUIBlip();

private:
	static constexpr int32 SampleRateHz = 22050;

	UPROPERTY()
	TMap<FName, TObjectPtr<USoundWaveProcedural>> Waves;

	USoundWaveProcedural* GetWave(FName Key) const;
	USoundWaveProcedural* BuildWave(FName Key, const TArray<float>& Samples);

	// Synth primitives (all deterministic; out values in -1..1).
	static void SineSweep(TArray<float>& Out, float DurS, float F0, float F1, float Vol, float DecayExp);
	static void NoiseBurst(TArray<float>& Out, float DurS, float Vol, float DecayExp, float Smooth, int32 Seed);
	static void SquareBuzz(TArray<float>& Out, float DurS, float Freq, float Vol, float DecayExp);
	static void MixInto(TArray<float>& Base, const TArray<float>& Layer);
	static TArray<float> Silence(float DurS);
};
