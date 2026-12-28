// Ruined City -- pooled noise ring implementation.
#include "RCNoiseRingPool.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "RCNoiseSubsystem.h"

ARCNoiseRingPool::ARCNoiseRingPool()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
#if WITH_EDITORONLY_DATA
	bIsEditorOnlyActor = false; // must exist in cooked game worlds too
#endif
}

void ARCNoiseRingPool::BeginPlay()
{
	Super::BeginPlay();
	Slots.SetNum(FMath::Max(1, PoolSize));
	if (UWorld* World = GetWorld())
	{
		if (URCNoiseSubsystem* Sub = World->GetSubsystem<URCNoiseSubsystem>())
		{
			Sub->OnNoiseEmitted.AddDynamic(this, &ARCNoiseRingPool::OnNoiseReceived);
		}
	}
}

void ARCNoiseRingPool::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (URCNoiseSubsystem* Sub = World->GetSubsystem<URCNoiseSubsystem>())
		{
			Sub->OnNoiseEmitted.RemoveDynamic(this, &ARCNoiseRingPool::OnNoiseReceived);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ARCNoiseRingPool::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bRingsEnabled)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Ground-plane circle: span X (south+) and Y (east+) axes per the stage-1
	// UE mapping (UE_X = three_Z, UE_Y = three_X).
	const FVector PlaneX(1.0f, 0.0f, 0.0f);
	const FVector PlaneY(0.0f, 1.0f, 0.0f);
	for (FRCRingSlot& Slot : Slots)
	{
		if (!Slot.bActive)
		{
			continue;
		}
		Slot.Age += DeltaSeconds;
		if (Slot.Age >= Slot.Life || Slot.MaxRadiusCm <= 0.0f)
		{
			Slot.bActive = false;
			continue;
		}
		const float T = FMath::Clamp(Slot.Age / Slot.Life, 0.0f, 1.0f);
		const float Ease = 1.0f - FMath::Square(1.0f - T); // fast-out expansion
		const float R = FMath::Lerp(50.0f, Slot.MaxRadiusCm, Ease);
		const FVector Center = Slot.Center + FVector(0.0f, 0.0f, 10.0f); // float above ground
		// Single-frame draw (LifeTime -1, non-persistent) redrawn every tick.
		DrawDebugCircle(World, Center, R, Slot.Segments, Slot.Color,
			false, -1.0f, 0, Slot.Thickness, PlaneX, PlaneY, false);
		// Faint static outline of the full audible radius for readability.
		DrawDebugCircle(World, Center, Slot.MaxRadiusCm, Slot.Segments, Slot.Color,
			false, -1.0f, 0, 1.0f, PlaneX, PlaneY, false);
	}
}

void ARCNoiseRingPool::SpawnRing(const FRCNoiseEvent& Event)
{
	if (!bRingsEnabled || Event.Radius <= 0.0f || Slots.Num() == 0)
	{
		return;
	}
	// Prefer a free slot; otherwise steal the oldest live ring.
	int32 Pick = INDEX_NONE;
	float OldestAge = -1.0f;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (!Slots[i].bActive)
		{
			Pick = i;
			break;
		}
		if (Slots[i].Age > OldestAge)
		{
			OldestAge = Slots[i].Age;
			Pick = i;
		}
	}
	FRCRingSlot& Slot = Slots[Pick];
	Slot.bActive = true;
	Slot.Center = Event.Origin;
	Slot.MaxRadiusCm = Event.Radius * 100.0f;
	Slot.Age = 0.0f;
	Slot.Life = FMath::Max(0.1f, RingLife);
	StyleForSource(Event.Source, Slot.Color, Slot.Thickness, Slot.Segments);
}

void ARCNoiseRingPool::OnNoiseReceived(const FRCNoiseEvent& NoiseEvent)
{
	SpawnRing(NoiseEvent);
}

void ARCNoiseRingPool::ClearRings()
{
	for (FRCRingSlot& Slot : Slots)
	{
		Slot.bActive = false;
	}
}

void ARCNoiseRingPool::SetRingsEnabled(bool bEnabled)
{
	bRingsEnabled = bEnabled;
	if (!bRingsEnabled)
	{
		ClearRings();
	}
}

void ARCNoiseRingPool::StyleForSource(ERCNoiseSource Source, FColor& OutColor, float& OutThickness, int32& OutSegments)
{
	// Palette from research/html-extract.md telegraph colors.
	switch (Source)
	{
	case ERCNoiseSource::Player:
		OutColor = FColor(255, 214, 64); OutThickness = 4.0f; OutSegments = 48;
		break;
	case ERCNoiseSource::Trap:
		OutColor = FColor(249, 115, 22); OutThickness = 8.0f; OutSegments = 48; // 0xf97316
		break;
	case ERCNoiseSource::Alarm:
		OutColor = FColor(239, 68, 68); OutThickness = 10.0f; OutSegments = 64; // 0xef4444
		break;
	case ERCNoiseSource::Ambient:
		OutColor = FColor(59, 130, 246); OutThickness = 2.0f; OutSegments = 32; // 0x3b82f6
		break;
	default:
		OutColor = FColor::White; OutThickness = 4.0f; OutSegments = 48;
		break;
	}
}
