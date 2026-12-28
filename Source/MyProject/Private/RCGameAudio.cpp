// Ruined City -- sample-based audio bank implementation.
#include "RCGameAudio.h"

#include "RC.h"
#include "RCProceduralAudio.h"
#include "RCZombieCharacter.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

namespace
{
	const TCHAR* const AudioRoot = TEXT("/Game/RuinedCity/Audio/");

	// Minimum gap between any two voice lines so they never talk over each other.
	constexpr double VoiceGap = 1.1;
	// Global caps for the horde: one growl and one impact cue per gap.
	constexpr double ZombieGrowlGap = 0.9;
	constexpr double ZombieImpactGap = 0.35;

	// ---- Zombie vocal audibility window (cm) ----
	// Design: a zombie growl is a SPOT sound, not a city-wide ambience. Full
	// volume inside 5 m, inverse-law falloff over the next 20 m, and nothing at
	// all beyond 25 m (the distance gate below is the hard edge; the attenuation
	// curve makes the last few metres fade out rather than cut).
	constexpr float ZombieVocalInnerRadiusCm = 500.0f;   // 5 m full-volume zone
	constexpr float ZombieVocalFalloffCm = 2000.0f;      // 5 m -> 25 m falloff
	constexpr float ZombieVocalAudibleRangeCm = ZombieVocalInnerRadiusCm + ZombieVocalFalloffCm; // 25 m
	// Groan chance ramp inside the band: full chance within 10 m, decaying to
	// ZombieGroanFarChance at the 25 m edge, so the shared growl slot almost
	// always goes to the zombie the player can actually hear up close.
	constexpr float ZombieGroanFullChanceRangeCm = 1000.0f;
	constexpr float ZombieGroanFarChance = 0.15f;

	// Cue ids as plain strings (FName made lazily so no static-init ordering risk).
	const TCHAR* const CueVoiceHurt = TEXT("vo_hurt");
	const TCHAR* const CueVoiceBitten = TEXT("vo_bitten");
	const TCHAR* const CueVoiceFire = TEXT("vo_fire");
	const TCHAR* const CueVoiceReload = TEXT("vo_reload");
	const TCHAR* const CueVoiceEmpty = TEXT("vo_empty");
	const TCHAR* const CueVoiceRun = TEXT("vo_run");
	const TCHAR* const CueVoiceTired = TEXT("vo_tired");
	const TCHAR* const CueVoiceDeath = TEXT("vo_death");
	const TCHAR* const CueSfxReload = TEXT("sfx_reload");
	const TCHAR* const CueSfxDry = TEXT("sfx_dry");
	const TCHAR* const CueSfxBite = TEXT("sfx_bite");
	const TCHAR* const CueSfxStep = TEXT("sfx_step");
	const TCHAR* const CueSfxRifleLoop = TEXT("sfx_rifle_loop");
	const TCHAR* const CueSfxFlashlightClick = TEXT("sfx_flashlight_click");
	const TCHAR* const CueAmbLop = TEXT("amb_city_loop");

	// Zombie vocal sample names per cue kind; returns the variant count.
	int32 ZombieAssetNames(EZombieSoundKind Kind, const TCHAR* Out[2])
	{
		switch (Kind)
		{
		case EZombieSoundKind::Groan:
			Out[0] = TEXT("sfx_zombie_growl_1");
			Out[1] = TEXT("sfx_zombie_growl_2");
			return 2;
		case EZombieSoundKind::Attack:
		case EZombieSoundKind::Hit:
			Out[0] = TEXT("sfx_zombie_attack");
			return 1;
		case EZombieSoundKind::Death:
			Out[0] = TEXT("sfx_zombie_death");
			return 1;
		default:
			return 0;
		}
	}
}

URCGameAudio* URCGameAudio::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<URCGameAudio>() : nullptr;
}

double URCGameAudio::Now() const
{
	const UWorld* World = GetWorld();
	return World ? static_cast<double>(World->GetTimeSeconds()) : 0.0;
}

USoundWave* URCGameAudio::LoadWave(const TCHAR* AssetName) const
{
	// Full object path: /Game/RuinedCity/Audio/<Name>.<Name>
	const FString Path = FString(TEXT("/Game/RuinedCity/Audio/")) + AssetName + TEXT(".") + AssetName;
	USoundWave* Wave = Cast<USoundWave>(StaticLoadObject(USoundWave::StaticClass(), nullptr, *Path));
	if (Wave == nullptr)
	{
		UE_LOG(LogRC, Verbose, TEXT("RCGameAudio: missing asset %s"), *Path);
	}
	return Wave;
}

USoundWave* URCGameAudio::FindWave(const FString& AssetName) const
{
	return AssetName.IsEmpty() ? nullptr : LoadWave(*AssetName);
}

void URCGameAudio::LoadCue(FName Cue, const TCHAR* const* AssetNames, int32 NumAssets,
	double Cooldown, float Chance)
{
	FRCGameAudioCue& Entry = Cues.FindOrAdd(Cue);
	for (int32 Index = 0; Index < NumAssets; ++Index)
	{
		if (USoundWave* Wave = LoadWave(AssetNames[Index]))
		{
			Entry.Waves.Add(Wave);
		}
	}
	CooldownSeconds.Add(Cue, Cooldown);
	CueChance.Add(Cue, FMath::Clamp(Chance, 0.0f, 1.0f));
	NextVariant.Add(Cue, 0);
}

void URCGameAudio::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	auto Cue = [this](FName Name, const TArray<const TCHAR*>& Names,
		double Cooldown, float Chance)
	{
		LoadCue(Name, Names.GetData(), Names.Num(), Cooldown, Chance);
	};

	// Voice lines: long cooldowns + chance rolls so lines never stack.
	Cue(CueVoiceHurt, { TEXT("vo_hurt_1"), TEXT("vo_hurt_2"), TEXT("vo_hurt_3") }, 2.5, 0.85f);
	Cue(CueVoiceBitten, { TEXT("vo_bitten_1"), TEXT("vo_bitten_2"), TEXT("vo_bitten_3") }, 2.5, 1.0f);
	Cue(CueVoiceFire, { TEXT("vo_fire_1"), TEXT("vo_fire_2"), TEXT("vo_fire_3") }, 7.0, 0.22f);
	Cue(CueVoiceReload, { TEXT("vo_reload_1"), TEXT("vo_reload_2") }, 4.0, 0.5f);
	Cue(CueVoiceEmpty, { TEXT("vo_empty_1") }, 2.0, 0.7f);
	Cue(CueVoiceRun, { TEXT("vo_run_1") }, 9.0, 0.35f);
	Cue(CueVoiceTired, { TEXT("vo_tired_1") }, 8.0, 0.8f);
	Cue(CueVoiceDeath, { TEXT("vo_death_1") }, 1.0, 1.0f);

	// Weapon / world effects.
	Cue(CueSfxReload, { TEXT("sfx_reload") }, 0.4, 1.0f);
	Cue(CueSfxDry, { TEXT("sfx_dry") }, 0.35, 1.0f);
	Cue(CueSfxBite, { TEXT("sfx_bite") }, 0.6, 1.0f);
	Cue(CueSfxStep, { TEXT("sfx_step_1"), TEXT("sfx_step_2"), TEXT("sfx_step_3") }, 0.12, 1.0f);
	Cue(CueSfxRifleLoop, { TEXT("sfx_rifle_loop") }, 0.0, 1.0f);
	// Weapon-light switch click: short cooldown so a fast double-toggle still
	// clicks both times but a repeated call in one frame does not stack.
	Cue(CueSfxFlashlightClick, { TEXT("sfx_flashlight_click") }, 0.05, 1.0f);
	Cue(CueAmbLop, { TEXT("amb_city_loop") }, 0.0, 1.0f);

	int32 Loaded = 0;
	for (const TPair<FName, FRCGameAudioCue>& Pair : Cues)
	{
		Loaded += Pair.Value.Waves.Num();
	}
	UE_LOG(LogRC, Log, TEXT("RCGameAudio: %d sound waves loaded from %s"), Loaded, AudioRoot);
}

USoundWave* URCGameAudio::PickWave(FName Cue)
{
	const FRCGameAudioCue* Entry = Cues.Find(Cue);
	if (Entry == nullptr || Entry->Waves.Num() == 0)
	{
		return nullptr;
	}
	int32& Next = NextVariant.FindOrAdd(Cue);
	// Round-robin keeps variants from repeating back to back.
	const int32 Index = Next % Entry->Waves.Num();
	Next = (Index + 1) % Entry->Waves.Num();
	return Entry->Waves[Index].Get();
}

int32 URCGameAudio::GetCueWaveCount(FName Cue) const
{
	const FRCGameAudioCue* Entry = Cues.Find(Cue);
	return Entry ? Entry->Waves.Num() : 0;
}

bool URCGameAudio::Play2D(FName Cue, float Volume, float PitchJitter)
{
	const double Time = Now();
	if (const double* Allowed = NextAllowed.Find(Cue))
	{
		if (Time < *Allowed)
		{
			return false;
		}
	}
	if (const float* Chance = CueChance.Find(Cue))
	{
		if (*Chance < 1.0f && FMath::FRand() > *Chance)
		{
			// Burn the cooldown so the roll is not retried every frame.
			NextAllowed.Add(Cue, Time + CooldownSeconds.FindRef(Cue));
			return false;
		}
	}
	USoundWave* Wave = PickWave(Cue);
	if (Wave == nullptr)
	{
		return false;
	}
	// Voice lines share one gap so two different lines never overlap.
	const bool bVoice = Cue.ToString().StartsWith(TEXT("vo_"));
	if (bVoice)
	{
		if (Time < NextVoiceTime)
		{
			return false;
		}
		NextVoiceTime = Time + VoiceGap;
	}
	const float Pitch = PitchJitter > 0.0f ? 1.0f + FMath::FRandRange(-PitchJitter, PitchJitter) : 1.0f;
	UGameplayStatics::PlaySound2D(GetWorld(), Wave, Volume, Pitch);
	NextAllowed.Add(Cue, Time + CooldownSeconds.FindRef(Cue));
	return true;
}

float URCGameAudio::GetZombieAudibleRangeCm()
{
	return ZombieVocalAudibleRangeCm;
}

bool URCGameAudio::GetListenerLocation(const UWorld* World, FVector& OutLocation)
{
	if (World == nullptr)
	{
		return false;
	}
	// Camera view point is what the player actually hears through.
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		FVector ViewLocation = FVector::ZeroVector;
		FRotator ViewRotation = FRotator::ZeroRotator;
		PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
		if (!ViewLocation.IsNearlyZero())
		{
			OutLocation = ViewLocation;
			return true;
		}
		// A controller without a view (pre-possession / editor preview) reports
		// the origin; fall back to the pawn body so the gate still has a node.
		if (const APawn* Pawn = PC->GetPawn())
		{
			OutLocation = Pawn->GetActorLocation();
			return true;
		}
	}
	return false;
}

USoundAttenuation* URCGameAudio::GetZombieAttenuation()
{
	if (ZombieAttenuation != nullptr)
	{
		return ZombieAttenuation;
	}
	// Runtime attenuation asset: full volume within 5 m, inverse falloff over
	// the next 20 m, effectively silent at 25 m (GetZombieAudibleRangeCm()).
	// Linear falloff is for big background beds and stays loud most of its
	// range; inverse suits a spot sound that must be loud up close and gone
	// just past the next street.
	ZombieAttenuation = NewObject<USoundAttenuation>(this, TEXT("RCZombieAttenuation"));
	if (ZombieAttenuation != nullptr)
	{
		FSoundAttenuationSettings& S = ZombieAttenuation->Attenuation;
		S.bAttenuate = true;
		S.bSpatialize = true;
		S.DistanceAlgorithm = EAttenuationDistanceModel::Inverse;
		S.AttenuationShape = EAttenuationShape::Sphere;
		S.AttenuationShapeExtents = FVector(ZombieVocalInnerRadiusCm, 0.0f, 0.0f);
		S.FalloffDistance = ZombieVocalFalloffCm;
	}
	return ZombieAttenuation;
}

bool URCGameAudio::PlayZombieVocal(EZombieSoundKind Kind, const FVector& Location)
{
	const TCHAR* Names[2] = { nullptr, nullptr };
	const int32 Count = ZombieAssetNames(Kind, Names);
	if (Count <= 0)
	{
		return false;
	}

	// ---- Distance gate (BEFORE any shared slot is consumed) ----
	// A zombie outside the audible band must not burn the one global growl or
	// impact slot: otherwise a zombie 50 m away can be the single vocal the
	// player hears while the one 4 m behind them is starved by the cap.
	// No listener (editor/offline): fail open and play as asked.
	FVector Listener = FVector::ZeroVector;
	if (GetListenerLocation(GetWorld(), Listener))
	{
		const float DistanceCm = static_cast<float>(FVector::Dist(Location, Listener));
		if (DistanceCm > ZombieVocalAudibleRangeCm)
		{
			return false; // Too far to hear: no slot, no playback, no fallback.
		}
		// Nearest-wins fairness: inside the band a close groan keeps its full
		// chance while a far one fades out, so the shared slot overwhelmingly
		// goes to the zombie the player can actually hear.
		if (Kind == EZombieSoundKind::Groan)
		{
			const float Falloff = FMath::Clamp(
				(DistanceCm - ZombieGroanFullChanceRangeCm) /
				FMath::Max(1.0f, ZombieVocalAudibleRangeCm - ZombieGroanFullChanceRangeCm),
				0.0f, 1.0f);
			const float Chance = FMath::Lerp(1.0f, ZombieGroanFarChance, Falloff);
			if (Chance < 1.0f && FMath::FRand() > Chance)
			{
				return false; // Dropped quietly: also leaves the slot free.
			}
		}
	}

	const double Time = Now();
	// Global caps: the horde shares one growl and one impact slot.
	if (Kind == EZombieSoundKind::Groan)
	{
		if (Time < NextZombieGrowlTime)
		{
			return false;
		}
		NextZombieGrowlTime = Time + ZombieGrowlGap;
	}
	else
	{
		if (Time < NextZombieImpactTime)
		{
			return false;
		}
		NextZombieImpactTime = Time + ZombieImpactGap;
	}

	USoundWave* Wave = LoadWave(Names[FMath::RandRange(0, Count - 1)]);
	if (Wave == nullptr)
	{
		// Sample not imported yet: keep the old synthesized positional cue.
		if (URCProceduralAudio* Procedural = GetWorld() ? GetWorld()->GetSubsystem<URCProceduralAudio>() : nullptr)
		{
			Procedural->PlayZombieSound(Kind, Location);
			return true;
		}
		return false;
	}
	UGameplayStatics::SpawnSoundAtLocation(GetWorld(), Wave, Location, FRotator::ZeroRotator,
		Kind == EZombieSoundKind::Groan ? 0.7f : 1.0f,
		FMath::FRandRange(0.94f, 1.06f), 0.0f, GetZombieAttenuation());
	return true;
}

void URCGameAudio::StartAmbience()
{
	if (bAmbienceStarted || AmbienceComponent != nullptr)
	{
		return;
	}
	USoundWave* Wave = PickWave(CueAmbLop);
	if (Wave == nullptr)
	{
		return;
	}
	AmbienceComponent = UGameplayStatics::CreateSound2D(GetWorld(), Wave, 0.18f);
	if (AmbienceComponent != nullptr)
	{
		AmbienceComponent->bAutoDestroy = false;
		AmbienceComponent->bIsUISound = true; // keeps playing through pause
		AmbienceComponent->Play();
		bAmbienceStarted = true;
	}
}
