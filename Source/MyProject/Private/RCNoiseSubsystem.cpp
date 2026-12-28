// Ruined City -- noise bus implementation.
#include "RCNoiseSubsystem.h"

#include "EngineUtils.h"
#include "Perception/AISense_Hearing.h"
#include "RCCoverZone.h"
#include "URCBalanceData.h"

void URCNoiseSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Balance = NewObject<URCBalanceData>(this, URCBalanceData::StaticClass());
	Balance->LoadFromDefaultCSV(); // keeps compiled defaults if CSV is missing
	LastNoiseTime = -1000.0f;
	LastNoiseIntensity = 0.0f;
	LastNoiseRadius = 0.0f;
}

void URCNoiseSubsystem::Deinitialize()
{
	Balance = nullptr;
	Super::Deinitialize();
}

void URCNoiseSubsystem::EmitNoise(FVector Origin, float Radius, float Intensity, ERCNoiseSource Source)
{
	EmitNoiseFromInstigator(Origin, Radius, Intensity, Source, nullptr, NAME_None);
}

void URCNoiseSubsystem::EmitNoiseFromInstigator(FVector Origin, float Radius, float Intensity,
	ERCNoiseSource Source, AActor* Instigator, FName Tag)
{
	UWorld* World = GetWorld();
	if (!World || !Balance)
	{
		return;
	}
	const float ClampedIntensity = FMath::Clamp(Intensity, 0.0f, 1.0f);
	const float BaseRadius = FMath::Max(0.0f, Radius);
	// Cover applies only to attributed noises (a known actor standing in a zone).
	const float EffectiveRadius = (Instigator != nullptr)
		? ApplyCoverMultiplier(Instigator, BaseRadius) * ClampedIntensity
		: BaseRadius * ClampedIntensity;

	FRCNoiseEvent Event;
	Event.Origin = Origin;
	Event.Radius = EffectiveRadius;
	Event.Intensity = ClampedIntensity;
	Event.Source = Source;
	Event.Instigator = Instigator;
	Event.Time = World->GetTimeSeconds();
	Event.Tag = (Tag != NAME_None) ? Tag : TagForSource(Source);

	LastNoiseTime = Event.Time;
	LastNoiseIntensity = ClampedIntensity;
	LastNoiseRadius = EffectiveRadius;

	if (EffectiveRadius > 0.0f && ClampedIntensity > 0.0f)
	{
		// Loudness 1 + MaxRange in cm keeps the effective AI range exactly the
		// design radius (docs: effective range = MaxRange x Loudness).
		UAISense_Hearing::ReportNoiseEvent(World, Origin, 1.0f, Instigator,
			EffectiveRadius * 100.0f, Event.Tag);
	}
	OnNoiseEmitted.Broadcast(Event);
}

ERCStealthState URCNoiseSubsystem::CalcStealthState(bool bIsHidden, float EffectiveNoiseRadius) const
{
	const float LoudAt = Balance ? Balance->LoudThresholdRadius : 28.0f;
	if (EffectiveNoiseRadius >= LoudAt)
	{
		return ERCStealthState::Loud;
	}
	return bIsHidden ? ERCStealthState::Hidden : ERCStealthState::Normal;
}

float URCNoiseSubsystem::GetNoiseMeter01() const
{
	const UWorld* World = GetWorld();
	if (!World || LastNoiseIntensity <= 0.0f)
	{
		return 0.0f;
	}
	const float Decay = (Balance && Balance->NoiseMeterDecayTime > 0.0f)
		? Balance->NoiseMeterDecayTime : 2.0f;
	const float Age = World->GetTimeSeconds() - LastNoiseTime;
	if (Age >= Decay)
	{
		return 0.0f;
	}
	return LastNoiseIntensity * (1.0f - Age / Decay);
}

float URCNoiseSubsystem::ApplyCoverMultiplier(const AActor* Instigator, float Radius) const
{
	if (!Instigator)
	{
		return Radius;
	}
	if (ARCCoverZone::IsActorHiddenInAnyCover(GetWorld(), const_cast<AActor*>(Instigator)))
	{
		const float Mult = Balance ? Balance->CoverNoiseMultiplier : 0.25f;
		return Radius * FMath::Clamp(Mult, 0.01f, 1.0f);
	}
	return Radius;
}

FName URCNoiseSubsystem::TagForSource(ERCNoiseSource Source)
{
	switch (Source)
	{
	case ERCNoiseSource::Player:	 return FName(TEXT("RC.Player"));
	case ERCNoiseSource::Trap:		 return FName(TEXT("RC.Trap"));
	case ERCNoiseSource::Alarm:		 return FName(TEXT("RC.Alarm"));
	case ERCNoiseSource::Ambient:	 return FName(TEXT("RC.Ambient"));
	default:						 return FName(TEXT("RC.Unknown"));
	}
}
