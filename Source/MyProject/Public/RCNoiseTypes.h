// Ruined City -- shared stealth/noise types (Stage 1, frozen for all stages).
// Design sources: PRD.md (noise radii, HIDDEN/LOUD chip) + research/html-extract.md
// (telegraph colors) + stages/stage-1.md (frozen URCNoiseSubsystem signature).
#pragma once

#include "CoreMinimal.h"
#include "RCNoiseTypes.generated.h"

class AActor;

/** Who/what produced a noise event. Frozen set per stage-1 stealth brief. */
UENUM(BlueprintType)
enum class ERCNoiseSource : uint8
{
	Player	UMETA(DisplayName = "Player"),
	Trap	UMETA(DisplayName = "Trap"),
	Alarm	UMETA(DisplayName = "Alarm"),
	Ambient	UMETA(DisplayName = "Ambient")
};

/** HUD stealth chip state (PRD: HIDDEN/LOUD chip, foveal center). */
UENUM(BlueprintType)
enum class ERCStealthState : uint8
{
	Hidden	UMETA(DisplayName = "HIDDEN"),
	Normal	UMETA(DisplayName = "Normal"),
	Loud	UMETA(DisplayName = "LOUD")
};

/**
 * One broadcast noise event. Radii are in METERS (design space); systems that
 * need UE units multiply by 100. Radius here is the EFFECTIVE radius after
 * cover and intensity scaling, so rings, minimap, and AI all agree.
 */
USTRUCT(BlueprintType)
struct MYPROJECT_API FRCNoiseEvent
{
	GENERATED_BODY()

	FRCNoiseEvent()
		: Origin(FVector::ZeroVector)
		, Radius(0.0f)
		, Intensity(0.0f)
		, Source(ERCNoiseSource::Player)
		, Instigator(nullptr)
		, Time(0.0f)
		, Tag(NAME_None)
	{
	}

	/** World location of the noise (UE cm units, standard FVector). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	FVector Origin;

	/** Effective audible radius in meters (after cover x0.25 and intensity scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float Radius;

	/** Original 0-1 loudness; HUD noise meter reads this (decayed by subsystem). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float Intensity;

	/** Who/what made the noise; picks ring color, minimap glyph, AI tag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	ERCNoiseSource Source;

	/** Actor that caused the noise (may be null for ambient/world sounds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	TObjectPtr<AActor> Instigator;

	/** World time (seconds) when emitted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	float Time;

	/** Perception tag forwarded to UAISense_Hearing (e.g. "RC.Player"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Noise")
	FName Tag;
};

/** Broadcast by URCNoiseSubsystem for rings, minimap, HUD meter, and AI listeners. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRCNoiseEmitted, const FRCNoiseEvent&, NoiseEvent);
