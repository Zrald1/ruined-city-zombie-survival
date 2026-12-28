// Ruined City -- procedural audio implementation (Stage 4, solo-authored).
#include "RCProceduralAudio.h"

#include "RC.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

void URCProceduralAudio::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Slab thud: low drop + grit.
	{
		TArray<float> S = Silence(0.6f);
		TArray<float> Tone; SineSweep(Tone, 0.6f, 55.0f, 30.0f, 0.9f, 4.0f);
		TArray<float> Grit; NoiseBurst(Grit, 0.3f, 0.4f, 5.0f, 0.6f, 11);
		MixInto(S, Tone); MixInto(S, Grit);
		BuildWave(FName(TEXT("TrapSlab")), S);
	}
	// Gas hiss: long smoothed noise.
	{
		TArray<float> S; NoiseBurst(S, 1.2f, 0.5f, 1.5f, 0.85f, 22);
		BuildWave(FName(TEXT("TrapGas")), S);
	}
	// Glass crash: sharp noise + high pings.
	{
		TArray<float> S = Silence(1.0f);
		TArray<float> Crash; NoiseBurst(Crash, 1.0f, 0.9f, 6.0f, 0.1f, 33);
		MixInto(S, Crash);
		for (int32 P = 0; P < 3; ++P)
		{
			TArray<float> Ping; SineSweep(Ping, 0.15f, 2000.0f + P * 700.0f, 1800.0f + P * 600.0f, 0.3f, 8.0f);
			MixInto(S, Ping);
		}
		BuildWave(FName(TEXT("TrapGlass")), S);
	}
	// Canal buzz: square 120 Hz + spit.
	{
		TArray<float> S = Silence(0.9f);
		TArray<float> Buzz; SquareBuzz(Buzz, 0.9f, 120.0f, 0.5f, 2.0f);
		TArray<float> Spit; NoiseBurst(Spit, 0.9f, 0.25f, 2.0f, 0.2f, 44);
		MixInto(S, Buzz); MixInto(S, Spit);
		BuildWave(FName(TEXT("TrapCanal")), S);
	}
	// Wire twang: fundamental + 3rd harmonic decay.
	{
		TArray<float> S = Silence(0.5f);
		TArray<float> F1; SineSweep(F1, 0.5f, 180.0f, 170.0f, 0.7f, 6.0f);
		TArray<float> F3; SineSweep(F3, 0.3f, 540.0f, 510.0f, 0.25f, 8.0f);
		MixInto(S, F1); MixInto(S, F3);
		BuildWave(FName(TEXT("TrapWire")), S);
	}
	// Crane groan: low sweep + grind.
	{
		TArray<float> S = Silence(1.0f);
		TArray<float> Sweep; SineSweep(Sweep, 1.0f, 90.0f, 60.0f, 0.7f, 1.5f);
		TArray<float> Grind; NoiseBurst(Grind, 1.0f, 0.3f, 1.5f, 0.7f, 55);
		MixInto(S, Sweep); MixInto(S, Grind);
		BuildWave(FName(TEXT("TrapCrane")), S);
	}
	// Sniper crack: impulse + tail thump.
	{
		TArray<float> S = Silence(0.4f);
		TArray<float> Crack; NoiseBurst(Crack, 0.25f, 1.0f, 14.0f, 0.0f, 66);
		TArray<float> Tail; SineSweep(Tail, 0.4f, 120.0f, 50.0f, 0.5f, 5.0f);
		MixInto(S, Crack); MixInto(S, Tail);
		BuildWave(FName(TEXT("TrapSniper")), S);
	}
	// Siren: 6 s triangle-LFO wail 600-1200 Hz.
	{
		TArray<float> S; S.SetNumZeroed(SampleRateHz * 6);
		float Phase = 0.0f;
		for (int32 I = 0; I < S.Num(); ++I)
		{
			const float T = static_cast<float>(I) / SampleRateHz;
			const float Lfo = FMath::Abs(FMath::Fmod(T * 0.5f, 2.0f) - 1.0f); // 0-1-0
			const float Freq = 600.0f + Lfo * 600.0f;
			Phase += 2.0f * PI * Freq / SampleRateHz;
			S[I] = FMath::Sin(Phase) * 0.5f;
		}
		BuildWave(FName(TEXT("Siren")), S);
	}
	// Zombie groan: low sweep + vibrato + breath.
	{
		TArray<float> S = Silence(0.9f);
		for (int32 I = 0; I < S.Num(); ++I)
		{
			const float T = static_cast<float>(I) / SampleRateHz;
			const float Freq = 110.0f - T * 45.0f + FMath::Sin(T * 30.0f) * 8.0f;
			S[I] = FMath::Sin(2.0f * PI * Freq * T) * 0.55f * FMath::Exp(-T * 1.5f);
		}
		TArray<float> Breath; NoiseBurst(Breath, 0.9f, 0.2f, 1.5f, 0.75f, 77);
		MixInto(S, Breath);
		BuildWave(FName(TEXT("ZombieGroan")), S);
	}
	// Zombie snarl / hit / death rattle.
	{
		TArray<float> S = Silence(0.4f);
		TArray<float> Snarl; SquareBuzz(Snarl, 0.4f, 150.0f, 0.45f, 3.0f);
		TArray<float> Air; NoiseBurst(Air, 0.4f, 0.35f, 3.0f, 0.3f, 88);
		MixInto(S, Snarl); MixInto(S, Air);
		BuildWave(FName(TEXT("ZombieAttack")), S);
	}
	{
		TArray<float> S = Silence(0.2f);
		TArray<float> Thud; SineSweep(Thud, 0.2f, 200.0f, 80.0f, 0.8f, 10.0f);
		MixInto(S, Thud);
		BuildWave(FName(TEXT("ZombieHit")), S);
	}
	{
		TArray<float> S = Silence(1.1f);
		TArray<float> Rattle; SineSweep(Rattle, 1.1f, 140.0f, 50.0f, 0.6f, 2.5f);
		TArray<float> Air; NoiseBurst(Air, 1.1f, 0.25f, 2.5f, 0.5f, 99);
		MixInto(S, Rattle); MixInto(S, Air);
		BuildWave(FName(TEXT("ZombieDeath")), S);
	}
	// Checkpoint chime: 660 + 990 two-step.
	{
		TArray<float> S = Silence(0.5f);
		TArray<float> A; SineSweep(A, 0.25f, 660.0f, 660.0f, 0.4f, 4.0f);
		TArray<float> B; SineSweep(B, 0.25f, 990.0f, 990.0f, 0.4f, 4.0f);
		MixInto(S, A);
		for (int32 I = 0; I < B.Num() && I + SampleRateHz / 4 < S.Num(); ++I)
		{
			S[I + SampleRateHz / 4] += B[I];
		}
		BuildWave(FName(TEXT("Chime")), S);
	}
	// UI blip.
	{
		TArray<float> S; SineSweep(S, 0.12f, 880.0f, 880.0f, 0.35f, 6.0f);
		BuildWave(FName(TEXT("Blip")), S);
	}
	UE_LOG(LogRC, Log, TEXT("RCProceduralAudio: %d cues synthesized."), Waves.Num());
}

TArray<float> URCProceduralAudio::Silence(float DurS)
{
	TArray<float> S;
	S.SetNumZeroed(FMath::Max(1, FMath::RoundToInt(DurS * SampleRateHz)));
	return S;
}

void URCProceduralAudio::SineSweep(TArray<float>& Out, float DurS, float F0, float F1, float Vol, float DecayExp)
{
	const int32 N = FMath::Max(1, FMath::RoundToInt(DurS * SampleRateHz));
	Out.SetNumZeroed(N);
	float Phase = 0.0f;
	for (int32 I = 0; I < N; ++I)
	{
		const float T = static_cast<float>(I) / SampleRateHz;
		const float K = static_cast<float>(I) / N;
		const float Freq = F0 + (F1 - F0) * K;
		Phase += 2.0f * PI * Freq / SampleRateHz;
		Out[I] = FMath::Sin(Phase) * Vol * FMath::Exp(-T * DecayExp / FMath::Max(DurS, 0.001f) * 3.0f);
	}
}

void URCProceduralAudio::NoiseBurst(TArray<float>& Out, float DurS, float Vol, float DecayExp, float Smooth, int32 Seed)
{
	const int32 N = FMath::Max(1, FMath::RoundToInt(DurS * SampleRateHz));
	Out.SetNumZeroed(N);
	FRandomStream Rng(Seed);
	float Last = 0.0f;
	for (int32 I = 0; I < N; ++I)
	{
		const float T = static_cast<float>(I) / SampleRateHz;
		const float Raw = Rng.FRandRange(-1.0f, 1.0f);
		Last = Last * Smooth + Raw * (1.0f - Smooth);
		Out[I] = Last * Vol * FMath::Exp(-T * DecayExp / FMath::Max(DurS, 0.001f) * 3.0f);
	}
}

void URCProceduralAudio::SquareBuzz(TArray<float>& Out, float DurS, float Freq, float Vol, float DecayExp)
{
	const int32 N = FMath::Max(1, FMath::RoundToInt(DurS * SampleRateHz));
	Out.SetNumZeroed(N);
	for (int32 I = 0; I < N; ++I)
	{
		const float T = static_cast<float>(I) / SampleRateHz;
		const float S = FMath::Sin(2.0f * PI * Freq * T) >= 0.0f ? 1.0f : -1.0f;
		Out[I] = S * Vol * 0.6f * FMath::Exp(-T * DecayExp / FMath::Max(DurS, 0.001f) * 3.0f);
	}
}

void URCProceduralAudio::MixInto(TArray<float>& Base, const TArray<float>& Layer)
{
	const int32 N = FMath::Min(Base.Num(), Layer.Num());
	for (int32 I = 0; I < N; ++I)
	{
		Base[I] = FMath::Clamp(Base[I] + Layer[I], -1.0f, 1.0f);
	}
}

USoundWaveProcedural* URCProceduralAudio::BuildWave(FName Key, const TArray<float>& Samples)
{
	URCProceduralWave* Wave = NewObject<URCProceduralWave>(this);
	Wave->InitWave(SampleRateHz, 1, static_cast<float>(Samples.Num()) / SampleRateHz);
	TArray<uint8> Bytes;
	Bytes.SetNumUninitialized(Samples.Num() * sizeof(int16));
	int16* Dst = reinterpret_cast<int16*>(Bytes.GetData());
	for (int32 I = 0; I < Samples.Num(); ++I)
	{
		Dst[I] = static_cast<int16>(FMath::Clamp(Samples[I], -1.0f, 1.0f) * 32767.0f);
	}
	Wave->QueueAudio(Bytes.GetData(), Bytes.Num());
	Waves.Add(Key, Wave);
	return Wave;
}

USoundWaveProcedural* URCProceduralAudio::GetWave(FName Key) const
{
	if (TObjectPtr<USoundWaveProcedural> const* Found = Waves.Find(Key))
	{
		return Found->Get();
	}
	return nullptr;
}

void URCProceduralAudio::PlayTrapSound(ERCTrapKind Kind, const FVector& Location)
{
	static const FName Keys[] = {
		FName(TEXT("TrapSlab")), FName(TEXT("TrapGas")), FName(TEXT("TrapGlass")),
		FName(TEXT("TrapCanal")), FName(TEXT("TrapWire")), FName(TEXT("TrapCrane")),
		FName(TEXT("TrapSniper")),
	};
	const int32 Idx = static_cast<int32>(Kind);
	if (Idx < 0 || Idx >= 7 || !Waves.Contains(Keys[Idx]))
	{
		return;
	}
	UGameplayStatics::SpawnSoundAtLocation(this, Waves[Keys[Idx]], Location);
}

void URCProceduralAudio::PlaySiren(const FVector& Location)
{
	if (USoundWaveProcedural* W = GetWave(FName(TEXT("Siren"))))
	{
		UGameplayStatics::SpawnSoundAtLocation(this, W, Location);
	}
}

void URCProceduralAudio::PlayZombieSound(EZombieSoundKind Kind, const FVector& Location)
{
	FName Key = FName(TEXT("ZombieGroan"));
	switch (Kind)
	{
	case EZombieSoundKind::Groan:  Key = FName(TEXT("ZombieGroan")); break;
	case EZombieSoundKind::Attack: Key = FName(TEXT("ZombieAttack")); break;
	case EZombieSoundKind::Hit:    Key = FName(TEXT("ZombieHit")); break;
	case EZombieSoundKind::Death:  Key = FName(TEXT("ZombieDeath")); break;
	default: break;
	}
	if (USoundWaveProcedural* W = GetWave(Key))
	{
		UGameplayStatics::SpawnSoundAtLocation(this, W, Location, FRotator::ZeroRotator,
			1.0f, FMath::FRandRange(0.92f, 1.08f));
	}
}

void URCProceduralAudio::PlayCheckpointChime()
{
	if (USoundWaveProcedural* W = GetWave(FName(TEXT("Chime"))))
	{
		UGameplayStatics::PlaySound2D(this, W);
	}
}

void URCProceduralAudio::PlayUIBlip()
{
	if (USoundWaveProcedural* W = GetWave(FName(TEXT("Blip"))))
	{
		UGameplayStatics::PlaySound2D(this, W);
	}
}
