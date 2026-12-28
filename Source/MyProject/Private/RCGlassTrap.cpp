// Ruined City -- glass trap implementation (Stage 4, solo-authored).
#include "RCGlassTrap.h"

#include "RC.h"
#include "RCNoiseSubsystem.h"
#include "RCNoiseTypes.h"
#include "RCProceduralAudio.h"
#include "Engine/World.h"

ARCGlassTrap::ARCGlassTrap()
{
	Kind = ERCTrapKind::GlassField;
	CauseTag = FName(TEXT("TrapGlass"));
	TriggerRadiusM = 4.0f;
	TelegraphS = 0.2f; // Near-instant crack underfoot.
	KillRadiusM = 0.0f;
	FireNoiseRadiusM = 110.0f; // H9: the 110 m dinner bell.
	CoachEvent = FName(TEXT("trap_glass")); // H10: run/hide.
	bOneShot = false;
	ResetDelayS = 20.0f; // Fresh panes re-arm the field.
}

void ARCGlassTrap::FireTrap()
{
	// Deliberately no victims: glass kills nobody, it summons everybody.
	if (URCNoiseSubsystem* Noise = GetWorld()->GetSubsystem<URCNoiseSubsystem>())
	{
		Noise->EmitNoise(GetActorLocation(), FireNoiseRadiusM, 1.0f, ERCNoiseSource::Trap);
	}
	if (URCProceduralAudio* Audio = GetWorld()->GetSubsystem<URCProceduralAudio>())
	{
		Audio->PlayTrapSound(Kind, GetActorLocation());
	}
	UE_LOG(LogRC, Log, TEXT("Trap %s shattered (110 m ring)."), *TrapId.ToString());
}
