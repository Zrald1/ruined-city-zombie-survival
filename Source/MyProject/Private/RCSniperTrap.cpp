// Ruined City -- sniper trap implementation (Stage 4, solo-authored).
#include "RCSniperTrap.h"

#include "RC.h"
#include "RCCoverZone.h"
#include "RCNoiseSubsystem.h"
#include "RCNoiseTypes.h"
#include "RCProceduralAudio.h"
#include "Engine/World.h"

ARCSniperTrap::ARCSniperTrap()
{
	Kind = ERCTrapKind::SniperNest;
	CauseTag = FName(TEXT("TrapSniper"));
	TriggerRadiusM = 12.0f;
	TelegraphS = 1.5f; // H14: the 1.5 s rule.
	KillRadiusM = 12.0f;
	FireNoiseRadiusM = 60.0f; // The crack echoes down the overpass.
	bOneShot = false;
	ResetDelayS = 4.0f; // Re-aim cadence.
}

void ARCSniperTrap::FireTrap()
{
	TArray<AActor*> Victims;
	CollectVictims(Victims);
	int32 Dropped = 0;
	int32 Spared = 0;
	for (AActor* V : Victims)
	{
		// Cover defeats the shot: hidden pawns live, the crack still rings.
		if (ARCCoverZone::IsActorHiddenInAnyCover(GetWorld(), V))
		{
			++Spared;
			continue;
		}
		KillVictim(V);
		++Dropped;
	}
	if (URCNoiseSubsystem* Noise = GetWorld()->GetSubsystem<URCNoiseSubsystem>())
	{
		Noise->EmitNoise(GetActorLocation(), FireNoiseRadiusM, 1.0f, ERCNoiseSource::Trap);
	}
	if (URCProceduralAudio* Audio = GetWorld()->GetSubsystem<URCProceduralAudio>())
	{
		Audio->PlayTrapSound(Kind, GetActorLocation());
	}
	UE_LOG(LogRC, Log, TEXT("Trap %s fired (%d dropped, %d spared by cover)."),
		*TrapId.ToString(), Dropped, Spared);
}
